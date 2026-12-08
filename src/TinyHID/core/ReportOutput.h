#pragma once
/**
 * @file ReportOutput.h
 * @brief Base class for outputs that act as an HID device with the composite descriptor
 * (USB device, BLE peripheral, Bluetooth Classic device, Linux uhid).
 */
#include "HIDDescriptors.h"
#include "HIDOutput.h"
#include "InputState.h"

namespace thid {

/**
 * @brief Turns normalized events into reports of the composite descriptor.
 *
 * Merges the state of all devices (InputState) and calls sendReport() with the report
 * id and the report bytes. A subclass only implements sendReport() and the transport.
 * Select the descriptor parts with setParts() before begin().
 */
class ReportOutput : public HIDOutput {
 public:
  /// Selects the parts of the composite descriptor (DescriptorPart bits); call before begin().
  void setParts(uint8_t parts) { parts_ = parts; }
  /// Returns the selected parts (DescriptorPart bits).
  uint8_t parts() const { return parts_; }

  /// Writes the report descriptor for the selected parts; returns its length.
  size_t descriptor(uint8_t* buf, size_t size) const { return buildReportDescriptor(buf, size, parts_); }
  /// Length of the report descriptor for the selected parts.
  size_t descriptorSize() const { return reportDescriptorSize(parts_); }

  /// The event types of the selected descriptor parts.
  uint16_t supportedMask() const override {
    uint16_t m = eventMask(EventType::DeviceAdded) | eventMask(EventType::DeviceRemoved) |
                 eventMask(EventType::ReleaseAll);
    if (parts_ & PartKeyboard) m |= eventMask(EventType::Keyboard);
    if (parts_ & (PartMouse | PartAbsMouse)) m |= eventMask(EventType::Mouse);
    if (parts_ & PartConsumer) m |= eventMask(EventType::Consumer);
    if (parts_ & PartGamepad) m |= eventMask(EventType::Gamepad);
    return m;
  }

  /// Builds the matching report and sends it with sendReport().
  bool write(const HIDEvent& e) override {
    switch (e.type) {
      case EventType::Mouse:
        state_.apply(e);
        if (e.mouse.absolute && (parts_ & PartAbsMouse)) {
          uint8_t r[AbsMouseReportSize];
          return sendReport(ReportAbsMouse, r, reports::absMouse(e.mouse.buttons, e.mouse.x, e.mouse.y, e.mouse.wheel, r));
        }
        if (!e.mouse.absolute && (parts_ & PartMouse)) {
          lastButtons_ = state_.mouseButtons();
          uint8_t r[MouseReportSize];
          return sendReport(ReportMouse, r,
                            reports::mouse(lastButtons_, e.mouse.x, e.mouse.y, e.mouse.wheel, e.mouse.pan, r));
        }
        return false;
      case EventType::Gamepad: {
        if (!(parts_ & PartGamepad)) return false;
        uint8_t r[GamepadReportSize];
        return sendReport(ReportGamepad, r, reports::gamepad(e.gamepad, r));
      }
      case EventType::Keyboard:
      case EventType::Consumer:
      case EventType::DeviceRemoved:
      case EventType::ReleaseAll:
        state_.apply(e);
        if (e.type == EventType::ReleaseAll || e.type == EventType::DeviceRemoved) {
          if (parts_ & PartGamepad) {
            GamepadData g{};
            g.hat = kHatCentered;
            uint8_t r[GamepadReportSize];
            sendReport(ReportGamepad, r, reports::gamepad(g, r));
          }
        }
        return sendChanges();
      default:
        return true;
    }
  }

  /// Sends reports that release everything (e.g. after a reconnect of the host).
  void releaseAll() {
    state_.reset();
    sendChanges(true);
  }

 protected:
  /// Sends one input report; `data` has no report id byte.
  virtual bool sendReport(uint8_t reportId, const uint8_t* data, size_t len) = 0;

  /// Current combined state of all devices.
  const InputState& state() const { return state_; }

 private:
  uint8_t parts_ = PartKeyboardMouse;
  InputState state_;
  KeyboardData lastKeyboard_{};
  uint16_t lastConsumer_ = 0;
  uint8_t lastButtons_ = 0;

  bool sendChanges(bool force = false) {
    bool ok = true;
    const KeyboardData& kb = state_.keyboard();
    if ((parts_ & PartKeyboard) && (force || memcmp(&kb, &lastKeyboard_, sizeof(kb)) != 0)) {
      uint8_t r[KeyboardReportSize];
      ok &= sendReport(ReportKeyboard, r, reports::keyboard(kb, r));
      lastKeyboard_ = kb;
    }
    if ((parts_ & PartConsumer) && (force || state_.consumerUsage() != lastConsumer_)) {
      uint8_t r[ConsumerReportSize];
      ok &= sendReport(ReportConsumer, r, reports::consumer(state_.consumerUsage(), r));
      lastConsumer_ = state_.consumerUsage();
    }
    if ((parts_ & PartMouse) && (force || state_.mouseButtons() != lastButtons_)) {
      uint8_t r[MouseReportSize];
      ok &= sendReport(ReportMouse, r, reports::mouse(state_.mouseButtons(), 0, 0, 0, 0, r));
      lastButtons_ = state_.mouseButtons();
    }
    return ok;
  }
};

}  // namespace thid
