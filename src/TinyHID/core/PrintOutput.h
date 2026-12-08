#pragma once
/**
 * @file PrintOutput.h
 * @brief Output that prints every event in readable form (debugging).
 */
#include "HIDOutput.h"

namespace thid {

/**
 * @brief Writes one text line per event to a Print, e.g. Serial.
 *
 * Example lines:
 * `[0:1] keyboard mod=02 keys=04 00 00 00 00 00`, `[1:0] mouse btn=01 x=-3 y=5 wheel=0 pan=0`.
 */
class PrintOutput : public HIDOutput {
 public:
  /// Prints the events selected by `mask` to `out`.
  explicit PrintOutput(Print& out, uint16_t mask = kAllEvents) : out_(out), mask_(mask) {}
  /// Nothing to start: always true.
  bool begin() override { return true; }
  /// Returns "print".
  const char* name() const override { return "print"; }
  /// Returns the mask set in the constructor.
  uint16_t supportedMask() const override { return mask_; }

  /// Prints the event as one line.
  bool write(const HIDEvent& e) override {
    char line[220];
    int n = snprintf(line, sizeof(line), "[%u:%u] %s", e.source, e.device, toString(e.type));
    auto add = [&](const char* fmt, auto... args) {
      if (n < (int)sizeof(line)) n += snprintf(line + n, sizeof(line) - n, fmt, args...);
    };
    switch (e.type) {
      case EventType::Keyboard:
        add(" mod=%02x keys=%02x %02x %02x %02x %02x %02x", e.keyboard.modifiers, e.keyboard.keys[0],
            e.keyboard.keys[1], e.keyboard.keys[2], e.keyboard.keys[3], e.keyboard.keys[4], e.keyboard.keys[5]);
        break;
      case EventType::Mouse:
        add(" %s btn=%02x x=%d y=%d wheel=%d pan=%d", e.mouse.absolute ? "abs" : "rel", e.mouse.buttons, e.mouse.x,
            e.mouse.y, e.mouse.wheel, e.mouse.pan);
        break;
      case EventType::Consumer:
        add(" usage=0x%03x", e.consumer.usage);
        break;
      case EventType::Gamepad:
        add(" axes=%d %d %d %d %d %d hat=%u buttons=%08lx", e.gamepad.axes[0], e.gamepad.axes[1], e.gamepad.axes[2],
            e.gamepad.axes[3], e.gamepad.axes[4], e.gamepad.axes[5], e.gamepad.hat, (unsigned long)e.gamepad.buttons);
        break;
      case EventType::Raw:
        add(" id=%u len=%u:", e.raw.reportId, e.raw.len);
        for (int i = 0; i < e.raw.len && i < 32; i++) add(" %02x", e.raw.data[i]);
        break;
      case EventType::Descriptor:
        add(" %u/%u (+%u)", e.descriptor.offset, e.descriptor.total, e.descriptor.len);
        break;
      case EventType::DeviceAdded:
        add(" %s %04x:%04x kinds=%u '%s'", toString(e.info.transport), e.info.vid, e.info.pid, e.info.kinds,
            e.info.name);
        break;
      default:
        break;
    }
    if (n > (int)sizeof(line) - 3) n = sizeof(line) - 3;
    line[n++] = '\r';
    line[n++] = '\n';
    out_.write((const uint8_t*)line, (size_t)n);
    return true;
  }

 private:
  Print& out_;
  uint16_t mask_;
};

}  // namespace thid
