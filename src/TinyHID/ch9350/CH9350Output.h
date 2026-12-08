#pragma once
/**
 * @file CH9350Output.h
 * @brief Sends keyboard and mouse events to a PC through a CH9350L in upper computer mode.
 */
#include "../core/HIDOutput.h"
#include "../core/HIDReportParser.h"
#include "../core/InputState.h"
#include "CH9350Protocol.h"

namespace thid {

/**
 * @brief Drives a CH9350L in upper computer mode (SEL low); its USB port goes to the PC.
 *
 * Default frame format (Format::Simple) are the frames of working states 2/3/4:
 * `57 AB 01` keyboard, `57 AB 02` relative mouse (state 2: S0 low) or `57 AB 04`
 * absolute mouse (states 3/4: S1 low, call setAbsolute(true)).
 * Format::KeyValue sends 0x83 key value frames as used between two modules in state 1.
 * Consumer and gamepad events are not supported by the chip.
 */
class CH9350Output : public HIDOutput {
 public:
  /// Frame format: Simple (working states 2/3/4) or KeyValue (0x83 frames of state 1).
  enum class Format : uint8_t { Simple, KeyValue };

  /// Writes the frames for the module to `serial` (115200 baud by default).
  explicit CH9350Output(Stream& serial, const char* name = "ch9350-out") : io_(&serial), name_(name) {}

  /// Selects the frame format (default Format::Simple).
  void setFormat(Format f) { format_ = f; }
  /// The module emulates an absolute mouse (states 3/4): relative moves are integrated.
  void setAbsolute(bool abs) { absolute_ = abs; }

  /// Nothing to start: always true.
  bool begin() override { return true; }

  /// Sends the VID/PID command (states 2/3/4).
  void setVidPid(uint16_t vid, uint16_t pid) {
    uint8_t f[] = {ch9350proto::Header0, ch9350proto::Header1, ch9350proto::CmdSetVidPid, (uint8_t)vid, (uint8_t)(vid >> 8),
                   (uint8_t)pid, (uint8_t)(pid >> 8)};
    io_->write(f, sizeof(f));
  }

  /// Reads the module's status replies (keyboard LEDs).
  void loop() override {
    while (io_->available() > 0) {
      int c = io_->read();
      if (c < 0) break;
      if (parser_.add((uint8_t)c) && parser_.cmd() == ch9350proto::CmdReply && parser_.size() >= 8) {
        uint8_t leds = parser_.data()[4];
        if (leds != 0xFF) leds_ = leds & 0x07;
      }
    }
  }

  /// Returns the name given in the constructor.
  const char* name() const override { return name_; }
  /// Keyboard, mouse and release events (the chip has no consumer or gamepad).
  uint16_t supportedMask() const override {
    return eventMask(EventType::Keyboard) | eventMask(EventType::Mouse) | eventMask(EventType::DeviceRemoved) |
           eventMask(EventType::ReleaseAll);
  }
  /// Keyboard LEDs reported by the module (bit0 Num, bit1 Caps, bit2 Scroll).
  uint8_t keyboardLeds() const { return leds_; }

  /// Sends the keyboard or mouse frame for the event.
  bool write(const HIDEvent& e) override {
    switch (e.type) {
      case EventType::Keyboard:
      case EventType::DeviceRemoved:
      case EventType::ReleaseAll: {
        uint8_t oldButtons = state_.mouseButtons();
        KeyboardData old = state_.keyboard();
        state_.apply(e);
        bool ok = true;
        if (memcmp(&old, &state_.keyboard(), sizeof(old)) != 0) ok &= sendKeyboard(state_.keyboard());
        if (oldButtons != state_.mouseButtons()) ok &= sendMouse(state_.mouseButtons(), 0, 0, 0);
        return ok;
      }
      case EventType::Mouse: {
        state_.apply(e);
        if (e.mouse.absolute) {
          absX_ = e.mouse.x;
          absY_ = e.mouse.y;
          return sendMouse(state_.mouseButtons(), 0, 0, e.mouse.wheel);
        }
        return sendMouse(state_.mouseButtons(), e.mouse.x, e.mouse.y, e.mouse.wheel);
      }
      default:
        return false;
    }
  }

 private:
  Stream* io_;
  const char* name_;
  Format format_ = Format::Simple;
  bool absolute_ = false;
  InputState state_;
  ch9350proto::FrameParser parser_;
  uint8_t leds_ = 0;
  uint8_t serial_ = 0;
  int32_t absX_ = 16384, absY_ = 16384;

  bool sendKeyboard(const KeyboardData& k) {
    uint8_t r[8] = {k.modifiers, 0, k.keys[0], k.keys[1], k.keys[2], k.keys[3], k.keys[4], k.keys[5]};
    if (format_ == Format::KeyValue) {
      uint8_t f[16];
      uint8_t flag = (ch9350proto::FlagKeyboard << 4) | (0x02 << 1);  // keyboard, BIOS, port 1
      size_t n = ch9350proto::buildKeyValueFrame(ch9350proto::CmdKeyValue, flag, r, 8, serial_++, f);
      return io_->write(f, n) == n;
    }
    uint8_t f[11] = {ch9350proto::Header0, ch9350proto::Header1, ch9350proto::CmdKeyboard};
    memcpy(f + 3, r, 8);
    return io_->write(f, sizeof(f)) == sizeof(f);
  }

  bool sendMouse(uint8_t buttons, int32_t dx, int32_t dy, int32_t wheel) {
    if (absolute_) {
      absX_ = clamp(absX_ + dx, 0, 32767);
      absY_ = clamp(absY_ + dy, 0, 32767);
      int32_t x = (absX_ * 0x3FF) / 32767, y = (absY_ * 0x3FF) / 32767;
      uint8_t f[10] = {ch9350proto::Header0, ch9350proto::Header1, ch9350proto::CmdMouseAbs, 0x01, buttons,
                       (uint8_t)x, (uint8_t)(x >> 8), (uint8_t)y, (uint8_t)(y >> 8), (uint8_t)(int8_t)clamp(wheel, -127, 127)};
      return io_->write(f, sizeof(f)) == sizeof(f);
    }
    // relative moves larger than 127 are split
    bool ok = true;
    bool first = true;
    while (first || dx || dy || wheel) {
      first = false;
      int32_t sx = clamp(dx, -127, 127), sy = clamp(dy, -127, 127), sw = clamp(wheel, -127, 127);
      dx -= sx;
      dy -= sy;
      wheel -= sw;
      uint8_t r[4] = {buttons, (uint8_t)(int8_t)sx, (uint8_t)(int8_t)sy, (uint8_t)(int8_t)sw};
      if (format_ == Format::KeyValue) {
        uint8_t f[16];
        uint8_t flag = (ch9350proto::FlagMouse << 4) | (0x02 << 1);
        size_t n = ch9350proto::buildKeyValueFrame(ch9350proto::CmdKeyValue, flag, r, 4, serial_++, f);
        ok &= io_->write(f, n) == n;
      } else {
        uint8_t f[7] = {ch9350proto::Header0, ch9350proto::Header1, ch9350proto::CmdMouseRel, r[0], r[1], r[2], r[3]};
        ok &= io_->write(f, sizeof(f)) == sizeof(f);
      }
    }
    return ok;
  }

  static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }
};

}  // namespace thid
