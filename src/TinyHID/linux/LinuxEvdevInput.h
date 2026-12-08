#pragma once
/**
 * @file LinuxEvdevInput.h
 * @brief Linux input device (/dev/input/eventN) as event source.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "../core/HIDInput.h"
#include "../core/HIDReportParser.h"
#include "../core/Logger.h"
#include "LinuxKeymap.h"

namespace thid {

/**
 * @brief Reads keyboard, mouse, consumer keys and gamepad events from an evdev device.
 *
 * Needs read access to the device (root or group `input`). With grab=true the device is
 * grabbed exclusively, so its input no longer reaches the local desktop. If the device
 * disappears, DeviceRemoved is emitted and the input reopens it when it comes back.
 */
class LinuxEvdevInput : public HIDInput {
 public:
  /// Reads the evdev device at `path`; `grab` takes it exclusively.
  explicit LinuxEvdevInput(const char* path, bool grab = false, uint8_t device = 0)
      : grab_(grab), device_(device) {
    strncpy(path_, path, sizeof(path_) - 1);
  }
  ~LinuxEvdevInput() override { close(); }

  /// Opens the device.
  bool begin() override { return open(); }
  /// Closes the device.
  void end() override { close(); }
  /// True while the device is open.
  bool isConnected() const override { return fd_ >= 0; }
  /// Returns the device path.
  const char* name() const override { return path_; }
  /// DeviceKind bits detected from the capabilities.
  uint8_t kinds() const { return kinds_; }

  /// Reads the input events; reopens the device after it was removed.
  void loop() override {
    if (fd_ < 0) {
      if (millis() - lastTry_ > 1000) open();
      return;
    }
    input_event ev[64];
    while (true) {
      ssize_t n = ::read(fd_, ev, sizeof(ev));
      if (n < 0) {
        if (errno == EAGAIN || errno == EINTR) return;
        THID_LOGGER.warning("%s: %s", path_, strerror(errno));
        close();
        emit(HIDEvent::makeDeviceRemoved(device_));
        return;
      }
      if (n == 0) return;
      for (size_t i = 0; i < (size_t)n / sizeof(input_event); i++) handle(ev[i]);
    }
  }

  /// Prints the evdev devices with their names and detected kinds.
  static void listDevices(Print& out) {
    DIR* dir = opendir("/dev/input");
    if (!dir) return;
    while (dirent* de = readdir(dir)) {
      if (strncmp(de->d_name, "event", 5) != 0) continue;
      char path[300];
      snprintf(path, sizeof(path), "/dev/input/%s", de->d_name);
      int fd = ::open(path, O_RDONLY | O_NONBLOCK);
      if (fd < 0) {
        out.printf("%s: %s\r\n", path, strerror(errno));
        continue;
      }
      char name[128] = "?";
      ioctl(fd, EVIOCGNAME(sizeof(name)), name);
      uint8_t k = detectKinds(fd);
      out.printf("%s: %s%s%s%s%s\r\n", path, name, k & KindKeyboard ? " [keyboard]" : "",
                 k & KindMouse ? " [mouse]" : "", k & KindConsumer ? " [consumer]" : "",
                 k & KindGamepad ? " [gamepad]" : "");
      ::close(fd);
    }
    closedir(dir);
  }

 private:
  char path_[256] = {0};
  bool grab_;
  uint8_t device_;
  int fd_ = -1;
  uint32_t lastTry_ = 0;
  bool warned_ = false;
  uint8_t kinds_ = 0;
  bool absPointer_ = false;
  input_absinfo abs_[ABS_CNT];

  // state collected until SYN_REPORT
  KeyboardData kb_{};
  bool kbDirty_ = false;
  uint8_t buttons_ = 0;
  int32_t dx_ = 0, dy_ = 0, wheel_ = 0, pan_ = 0;
  bool mouseDirty_ = false;
  int32_t absX_ = 0, absY_ = 0;
  uint16_t consumer_ = 0;
  bool consumerDirty_ = false;
  GamepadData pad_{};
  int hatX_ = 0, hatY_ = 0;
  bool padDirty_ = false;

  static bool testBit(const unsigned long* bits, int bit) {
    return (bits[bit / (8 * sizeof(long))] >> (bit % (8 * sizeof(long)))) & 1;
  }

  static uint8_t detectKinds(int fd, bool* absPointer = nullptr) {
    unsigned long keyBits[KEY_CNT / (8 * sizeof(long)) + 1] = {0};
    unsigned long relBits[REL_CNT / (8 * sizeof(long)) + 1] = {0};
    unsigned long absBits[ABS_CNT / (8 * sizeof(long)) + 1] = {0};
    ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits);
    ioctl(fd, EVIOCGBIT(EV_REL, sizeof(relBits)), relBits);
    ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits);
    uint8_t k = 0;
    if (testBit(keyBits, KEY_A) && testBit(keyBits, KEY_Z)) k |= KindKeyboard;
    if (testBit(keyBits, KEY_VOLUMEUP) || testBit(keyBits, KEY_PLAYPAUSE)) k |= KindConsumer;
    if (testBit(relBits, REL_X) && testBit(relBits, REL_Y)) k |= KindMouse;
    bool pad = testBit(keyBits, BTN_GAMEPAD) || testBit(keyBits, BTN_JOYSTICK);
    if (pad && testBit(absBits, ABS_X)) k |= KindGamepad;
    bool absPtr = !pad && testBit(absBits, ABS_X) && testBit(absBits, ABS_Y) &&
                  (testBit(keyBits, BTN_TOUCH) || testBit(keyBits, BTN_LEFT)) && !testBit(relBits, REL_X);
    if (absPtr) k |= KindMouse;
    if (absPointer) *absPointer = absPtr;
    return k;
  }

  bool open() {
    lastTry_ = millis();
    fd_ = ::open(path_, O_RDONLY | O_NONBLOCK);
    if (fd_ < 0) {
      if (!warned_) THID_LOGGER.warning("%s: %s", path_, strerror(errno));
      warned_ = true;
      return false;
    }
    warned_ = false;
    if (grab_ && ioctl(fd_, EVIOCGRAB, 1) != 0) THID_LOGGER.warning("%s: grab failed", path_);
    char name[64] = "";
    ioctl(fd_, EVIOCGNAME(sizeof(name)), name);
    input_id id{};
    ioctl(fd_, EVIOCGID, &id);
    kinds_ = detectKinds(fd_, &absPointer_);
    for (int a = 0; a < ABS_CNT; a++) {
      abs_[a] = input_absinfo{};
      ioctl(fd_, EVIOCGABS(a), &abs_[a]);
    }
    resetState();
    THID_LOGGER.info("%s: opened '%s' %04x:%04x", path_, name, id.vendor, id.product);
    emit(HIDEvent::makeDeviceAdded(Transport::Linux, kinds_, id.vendor, id.product, name, device_));
    return true;
  }

  void close() {
    if (fd_ >= 0) {
      if (grab_) ioctl(fd_, EVIOCGRAB, 0);
      ::close(fd_);
      fd_ = -1;
    }
  }

  void resetState() {
    kb_ = KeyboardData{};
    buttons_ = 0;
    dx_ = dy_ = wheel_ = pan_ = 0;
    consumer_ = 0;
    pad_ = GamepadData{};
    pad_.hat = kHatCentered;
    hatX_ = hatY_ = 0;
    kbDirty_ = mouseDirty_ = consumerDirty_ = padDirty_ = false;
  }

  void setKey(uint8_t usage, bool down) {
    if (usage >= 0xE0 && usage <= 0xE7) {
      uint8_t bit = (uint8_t)(1u << (usage - 0xE0));
      kb_.modifiers = down ? (kb_.modifiers | bit) : (kb_.modifiers & ~bit);
      kbDirty_ = true;
      return;
    }
    int idx = -1;
    for (int i = 0; i < 6; i++)
      if (kb_.keys[i] == usage) idx = i;
    if (down && idx < 0) {
      for (int i = 0; i < 6; i++)
        if (kb_.keys[i] == 0) {
          kb_.keys[i] = usage;
          kbDirty_ = true;
          break;
        }
    } else if (!down && idx >= 0) {
      for (int i = idx; i < 5; i++) kb_.keys[i] = kb_.keys[i + 1];
      kb_.keys[5] = 0;
      kbDirty_ = true;
    }
  }

  void handle(const input_event& ev) {
    switch (ev.type) {
      case EV_KEY:
        handleKey(ev.code, ev.value);
        break;
      case EV_REL:
        if (ev.code == REL_X) dx_ += ev.value;
        else if (ev.code == REL_Y) dy_ += ev.value;
        else if (ev.code == REL_WHEEL) wheel_ += ev.value;
        else if (ev.code == REL_HWHEEL) pan_ += ev.value;
        else break;
        mouseDirty_ = true;
        break;
      case EV_ABS:
        handleAbs(ev.code, ev.value);
        break;
      case EV_SYN:
        if (ev.code == SYN_REPORT) flush();
        else if (ev.code == SYN_DROPPED) resetState();
        break;
      default:
        break;
    }
  }

  void handleKey(uint16_t code, int value) {
    if (value == 2) return;  // auto repeat
    bool down = value != 0;
    if (code >= BTN_MOUSE && code <= BTN_TASK) {
      static const uint8_t map[] = {ButtonLeft, ButtonRight, ButtonMiddle, ButtonBack, ButtonForward, 0, 0, 0};
      uint8_t bit = map[code - BTN_MOUSE];
      buttons_ = down ? (buttons_ | bit) : (buttons_ & ~bit);
      mouseDirty_ = true;
      return;
    }
    if (code == BTN_TOUCH && absPointer_) {
      buttons_ = down ? (buttons_ | ButtonLeft) : (buttons_ & ~ButtonLeft);
      mouseDirty_ = true;
      return;
    }
    if ((code >= BTN_JOYSTICK && code < BTN_DIGI) || (code >= BTN_TRIGGER_HAPPY && code < BTN_TRIGGER_HAPPY + 16)) {
      int bit;
      if (code >= BTN_GAMEPAD && code < BTN_DIGI) bit = code - BTN_GAMEPAD;           // south, east, ...
      else if (code >= BTN_TRIGGER_HAPPY) bit = 16 + (code - BTN_TRIGGER_HAPPY);
      else bit = code - BTN_JOYSTICK;                                                    // trigger, thumb, ...
      if (bit < 32) {
        pad_.buttons = down ? (pad_.buttons | (1u << bit)) : (pad_.buttons & ~(1u << bit));
        padDirty_ = true;
      }
      return;
    }
    uint16_t cu = linuxkeys::consumerFromKey(code);
    if (cu) {
      if (down) consumer_ = cu;
      else if (consumer_ == cu) consumer_ = 0;
      consumerDirty_ = true;
      return;
    }
    uint8_t usage = linuxkeys::hidFromKey(code);
    if (usage) setKey(usage, down);
  }

  void handleAbs(uint16_t code, int value) {
    if (absPointer_) {
      if (code == ABS_X) absX_ = HIDReportParser::scalePosition(value, abs_[ABS_X].minimum, abs_[ABS_X].maximum);
      else if (code == ABS_Y) absY_ = HIDReportParser::scalePosition(value, abs_[ABS_Y].minimum, abs_[ABS_Y].maximum);
      else return;
      mouseDirty_ = true;
      return;
    }
    if (code <= ABS_RZ) {
      pad_.axes[code - ABS_X] = HIDReportParser::scaleAxis(value, abs_[code].minimum, abs_[code].maximum);
      padDirty_ = true;
    } else if (code == ABS_HAT0X || code == ABS_HAT0Y) {
      (code == ABS_HAT0X ? hatX_ : hatY_) = value < 0 ? -1 : (value > 0 ? 1 : 0);
      static const uint8_t hat[3][3] = {{7, 0, 1}, {6, kHatCentered, 2}, {5, 4, 3}};  // [y+1][x+1]
      pad_.hat = hat[hatY_ + 1][hatX_ + 1];
      padDirty_ = true;
    }
  }

  void flush() {
    if (kbDirty_) emit(HIDEvent::makeKeyboard(kb_.modifiers, kb_.keys, device_));
    if (consumerDirty_) emit(HIDEvent::makeConsumer(consumer_, device_));
    if (mouseDirty_) {
      if (absPointer_) {
        emit(HIDEvent::makeAbsMouse(buttons_, (int16_t)absX_, (int16_t)absY_, 0, device_));
      } else {
        emit(HIDEvent::makeMouse(buttons_, clamp(dx_), clamp(dy_), clamp(wheel_), clamp(pan_), device_));
      }
    }
    if (padDirty_) emit(HIDEvent::makeGamepad(pad_.axes, pad_.hat, pad_.buttons, device_));
    kbDirty_ = mouseDirty_ = consumerDirty_ = padDirty_ = false;
    dx_ = dy_ = wheel_ = pan_ = 0;
  }

  static int16_t clamp(int32_t v) { return (int16_t)(v > 32767 ? 32767 : (v < -32767 ? -32767 : v)); }
};

}  // namespace thid
