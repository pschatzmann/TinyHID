#pragma once
/**
 * @file LinuxUInputOutput.h
 * @brief Creates virtual Linux input devices (/dev/uinput) from the events.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/uinput.h>

#include <initializer_list>
#include <sys/ioctl.h>
#include <unistd.h>

#include "../core/HIDOutput.h"
#include "../core/InputState.h"
#include "../core/Logger.h"
#include "LinuxKeymap.h"

namespace thid {

/**
 * @brief Virtual keyboard/mouse, absolute pointer and gamepad via uinput.
 *
 * The devices are created on the first event of their kind:
 * - "TinyHID keyboard/mouse": all keys, consumer keys, 5 mouse buttons, relative X/Y/wheel/pan
 * - "TinyHID pointer": absolute X/Y 0..32767 with buttons
 * - "TinyHID gamepad": 6 axes, hat, 32 buttons
 * Needs write access to /dev/uinput (root, or a udev rule).
 */
class LinuxUInputOutput : public HIDOutput {
 public:
  /// Creates virtual devices whose names start with `name`.
  explicit LinuxUInputOutput(const char* name = "TinyHID") { strncpy(prefix_, name, sizeof(prefix_) - 1); }
  ~LinuxUInputOutput() override { end(); }

  /// Checks that /dev/uinput can be opened.
  bool begin() override {
    int fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
      THID_LOGGER.error("/dev/uinput: %s", strerror(errno));
      return false;
    }
    ::close(fd);
    return true;
  }

  /// Removes the virtual devices.
  void end() override {
    for (int* fd : {&kbdFd_, &absFd_, &padFd_}) {
      if (*fd >= 0) {
        ioctl(*fd, UI_DEV_DESTROY);
        ::close(*fd);
        *fd = -1;
      }
    }
  }

  /// Returns "uinput".
  const char* name() const override { return "uinput"; }

  /// Sends the event to the matching virtual device.
  bool write(const HIDEvent& e) override {
    switch (e.type) {
      case EventType::Keyboard:
      case EventType::Consumer:
      case EventType::DeviceRemoved:
      case EventType::ReleaseAll:
        state_.apply(e);
        if (e.type == EventType::DeviceRemoved || e.type == EventType::ReleaseAll) {
          if (padFd_ >= 0) {
            GamepadData g{};
            g.hat = kHatCentered;
            sendGamepad(g);
          }
        }
        return syncKeys();
      case EventType::Mouse:
        state_.apply(e);
        if (e.mouse.absolute) return sendAbs(e.mouse);
        if (!syncKeys(false)) return false;
        if (e.mouse.x) emitEv(kbdFd_, EV_REL, REL_X, e.mouse.x);
        if (e.mouse.y) emitEv(kbdFd_, EV_REL, REL_Y, e.mouse.y);
        if (e.mouse.wheel) emitEv(kbdFd_, EV_REL, REL_WHEEL, e.mouse.wheel);
        if (e.mouse.pan) emitEv(kbdFd_, EV_REL, REL_HWHEEL, e.mouse.pan);
        return syn(kbdFd_);
      case EventType::Gamepad:
        return sendGamepad(e.gamepad);
      default:
        return true;
    }
  }

 private:
  char prefix_[48] = {0};
  int kbdFd_ = -1, absFd_ = -1, padFd_ = -1;
  InputState state_;
  KeyboardData sentKb_{};
  uint8_t sentButtons_ = 0;
  uint16_t sentConsumer_ = 0;
  uint8_t sentAbsButtons_ = 0;
  GamepadData sentPad_{};

  int create(const char* suffix, void (*setup)(int)) {
    int fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
      THID_LOGGER.error("/dev/uinput: %s", strerror(errno));
      return -1;
    }
    setup(fd);
    uinput_setup us{};
    us.id.bustype = BUS_VIRTUAL;
    us.id.vendor = 0x1209;
    us.id.product = 0x0001;
    snprintf(us.name, sizeof(us.name), "%s %s", prefix_, suffix);
    if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
      THID_LOGGER.error("uinput: creating '%s' failed: %s", us.name, strerror(errno));
      ::close(fd);
      return -1;
    }
    THID_LOGGER.info("uinput: created '%s'", us.name);
    return fd;
  }

  static void absSetup(int fd, uint16_t code, int min, int max) {
    uinput_abs_setup a{};
    a.code = code;
    a.absinfo.minimum = min;
    a.absinfo.maximum = max;
    ioctl(fd, UI_ABS_SETUP, &a);
  }

  bool ensureKbd() {
    if (kbdFd_ >= 0) return true;
    kbdFd_ = create("keyboard/mouse", [](int fd) {
      ioctl(fd, UI_SET_EVBIT, EV_KEY);
      ioctl(fd, UI_SET_EVBIT, EV_REL);
      ioctl(fd, UI_SET_EVBIT, EV_SYN);
      for (int u = 0; u < 256; u++)
        if (linuxkeys::hidToLinux[u]) ioctl(fd, UI_SET_KEYBIT, linuxkeys::hidToLinux[u]);
      for (auto& c : linuxkeys::consumerKeys) ioctl(fd, UI_SET_KEYBIT, c.key);
      for (int b = BTN_LEFT; b <= BTN_EXTRA; b++) ioctl(fd, UI_SET_KEYBIT, b);
      for (int r : {REL_X, REL_Y, REL_WHEEL, REL_HWHEEL}) ioctl(fd, UI_SET_RELBIT, r);
    });
    return kbdFd_ >= 0;
  }

  bool ensureAbs() {
    if (absFd_ >= 0) return true;
    absFd_ = create("pointer", [](int fd) {
      ioctl(fd, UI_SET_EVBIT, EV_KEY);
      ioctl(fd, UI_SET_EVBIT, EV_ABS);
      ioctl(fd, UI_SET_EVBIT, EV_REL);
      ioctl(fd, UI_SET_EVBIT, EV_SYN);
      for (int b = BTN_LEFT; b <= BTN_EXTRA; b++) ioctl(fd, UI_SET_KEYBIT, b);
      ioctl(fd, UI_SET_RELBIT, REL_WHEEL);
      ioctl(fd, UI_SET_ABSBIT, ABS_X);
      ioctl(fd, UI_SET_ABSBIT, ABS_Y);
      absSetup(fd, ABS_X, 0, 32767);
      absSetup(fd, ABS_Y, 0, 32767);
    });
    return absFd_ >= 0;
  }

  bool ensurePad() {
    if (padFd_ >= 0) return true;
    padFd_ = create("gamepad", [](int fd) {
      ioctl(fd, UI_SET_EVBIT, EV_KEY);
      ioctl(fd, UI_SET_EVBIT, EV_ABS);
      ioctl(fd, UI_SET_EVBIT, EV_SYN);
      for (int i = 0; i < 16; i++) ioctl(fd, UI_SET_KEYBIT, BTN_GAMEPAD + i);
      for (int i = 0; i < 16; i++) ioctl(fd, UI_SET_KEYBIT, BTN_TRIGGER_HAPPY + i);
      for (int a = ABS_X; a <= ABS_RZ; a++) {
        ioctl(fd, UI_SET_ABSBIT, a);
        absSetup(fd, (uint16_t)a, -32767, 32767);
      }
      for (int a : {ABS_HAT0X, ABS_HAT0Y}) {
        ioctl(fd, UI_SET_ABSBIT, a);
        absSetup(fd, (uint16_t)a, -1, 1);
      }
    });
    return padFd_ >= 0;
  }

  static void emitEv(int fd, uint16_t type, uint16_t code, int32_t value) {
    if (fd < 0) return;
    input_event ev{};
    ev.type = type;
    ev.code = code;
    ev.value = value;
    if (::write(fd, &ev, sizeof(ev)) != (ssize_t)sizeof(ev)) THID_LOGGER.debug("uinput write: %s", strerror(errno));
  }
  static bool syn(int fd) {
    emitEv(fd, EV_SYN, SYN_REPORT, 0);
    return fd >= 0;
  }

  /// Sends key/button/consumer changes; with `sync` a SYN_REPORT follows.
  bool syncKeys(bool sync = true) {
    const KeyboardData& kb = state_.keyboard();
    bool changed = memcmp(&kb, &sentKb_, sizeof(kb)) != 0 || state_.mouseButtons() != sentButtons_ ||
                   state_.consumerUsage() != sentConsumer_;
    if (!changed) return true;
    if (!ensureKbd()) return false;
    // modifiers
    for (int i = 0; i < 8; i++) {
      bool was = sentKb_.modifiers & (1 << i), is = kb.modifiers & (1 << i);
      if (was != is) emitEv(kbdFd_, EV_KEY, linuxkeys::keyFromHid((uint8_t)(0xE0 + i)), is);
    }
    for (uint8_t k : sentKb_.keys)  // released
      if (k && !memchr(kb.keys, k, 6) && linuxkeys::keyFromHid(k)) emitEv(kbdFd_, EV_KEY, linuxkeys::keyFromHid(k), 0);
    for (uint8_t k : kb.keys)  // pressed
      if (k && !memchr(sentKb_.keys, k, 6) && linuxkeys::keyFromHid(k)) emitEv(kbdFd_, EV_KEY, linuxkeys::keyFromHid(k), 1);
    static const uint16_t btn[] = {BTN_LEFT, BTN_RIGHT, BTN_MIDDLE, BTN_SIDE, BTN_EXTRA};
    for (int i = 0; i < 5; i++) {
      bool was = sentButtons_ & (1 << i), is = state_.mouseButtons() & (1 << i);
      if (was != is) emitEv(kbdFd_, EV_KEY, btn[i], is);
    }
    if (state_.consumerUsage() != sentConsumer_) {
      uint16_t oldKey = linuxkeys::keyFromConsumer(sentConsumer_);
      uint16_t newKey = linuxkeys::keyFromConsumer(state_.consumerUsage());
      if (oldKey) emitEv(kbdFd_, EV_KEY, oldKey, 0);
      if (newKey) emitEv(kbdFd_, EV_KEY, newKey, 1);
    }
    sentKb_ = kb;
    sentButtons_ = state_.mouseButtons();
    sentConsumer_ = state_.consumerUsage();
    return sync ? syn(kbdFd_) : true;
  }

  bool sendAbs(const MouseData& m) {
    if (!ensureAbs()) return false;
    emitEv(absFd_, EV_ABS, ABS_X, m.x);
    emitEv(absFd_, EV_ABS, ABS_Y, m.y);
    static const uint16_t btn[] = {BTN_LEFT, BTN_RIGHT, BTN_MIDDLE, BTN_SIDE, BTN_EXTRA};
    for (int i = 0; i < 5; i++) {
      bool was = sentAbsButtons_ & (1 << i), is = m.buttons & (1 << i);
      if (was != is) emitEv(absFd_, EV_KEY, btn[i], is);
    }
    sentAbsButtons_ = m.buttons;
    if (m.wheel) emitEv(absFd_, EV_REL, REL_WHEEL, m.wheel);
    return syn(absFd_);
  }

  bool sendGamepad(const GamepadData& g) {
    if (!ensurePad()) return false;
    for (int a = 0; a < 6; a++)
      if (g.axes[a] != sentPad_.axes[a]) emitEv(padFd_, EV_ABS, (uint16_t)(ABS_X + a), g.axes[a]);
    static const int8_t hx[] = {0, 1, 1, 1, 0, -1, -1, -1}, hy[] = {-1, -1, 0, 1, 1, 1, 0, -1};
    int x = g.hat < 8 ? hx[g.hat] : 0, y = g.hat < 8 ? hy[g.hat] : 0;
    emitEv(padFd_, EV_ABS, ABS_HAT0X, x);
    emitEv(padFd_, EV_ABS, ABS_HAT0Y, y);
    for (int b = 0; b < 32; b++) {
      bool was = sentPad_.buttons & (1u << b), is = g.buttons & (1u << b);
      if (was == is) continue;
      uint16_t code = b < 16 ? (uint16_t)(BTN_GAMEPAD + b) : (uint16_t)(BTN_TRIGGER_HAPPY + b - 16);
      emitEv(padFd_, EV_KEY, code, is);
    }
    sentPad_ = g;
    return syn(padFd_);
  }
};

}  // namespace thid
