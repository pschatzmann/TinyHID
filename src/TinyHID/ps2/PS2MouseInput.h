#pragma once
/**
 * @file PS2MouseInput.h
 * @brief PS/2 mouse as input: movement, wheel and up to 5 buttons.
 */
#include "PS2Input.h"

namespace thid {

/**
 * @brief Reads a PS/2 mouse and emits Mouse events.
 *
 * At start the mouse is reset and switched to IntelliMouse mode (wheel) and IntelliMouse
 * Explorer mode (wheel, buttons 4 and 5) if it supports them; then data reporting is enabled.
 * Mice without these modes work as 3 button mice.
 *
 * @code
 * PS2MouseInput mouse(6, 7);  // clock GPIO 6, data GPIO 7
 * bridge.addInput(mouse);
 * @endcode
 */
class PS2MouseInput : public PS2Input {
 public:
#if defined(ARDUINO)
  /// Mouse on the given GPIOs (clock must support interrupts).
  PS2MouseInput(uint8_t clockPin, uint8_t dataPin) : PS2Input(clockPin, dataPin) {}
#endif
  /// Mouse on an existing link.
  explicit PS2MouseInput(PS2Link& link) : PS2Input(link) {}

  /// Returns "ps2-mouse".
  const char* name() const override { return "ps2-mouse"; }

  /// Tries the wheel and 5 button modes at start (default true).
  void setExtensions(bool on) { extensions_ = on; }
  /// Samples per second: 10, 20, 40, 60, 80, 100 or 200 (default 100); call before begin().
  void setSampleRate(uint8_t rate) { rate_ = rate; }
  /// Device id after initialization: 0 standard, 3 wheel, 4 wheel and 5 buttons.
  uint8_t deviceId() const { return decoder_.id(); }

 protected:
  /// Resets the mouse, detects its extensions and enables data reporting.
  bool initDevice() override {
    initializing_ = true;
    bool ok = configure();
    initializing_ = false;
    return ok;
  }

  /// Decodes packets; 0xAA 0x00 at a packet start means the mouse was plugged in again.
  void onByte(uint8_t b) override {
    if (initializing_) return;
    if (pendingBat_) {
      pendingBat_ = false;
      if (b == 0x00) {
        reinit_ = true;
        return;
      }
      feed(ps2::BatOk);
    } else if (b == ps2::BatOk && decoder_.atStart()) {
      pendingBat_ = true;
      return;
    }
    feed(b);
  }

  /// Set scaling 1:1 (the default): changes nothing, but the mouse must acknowledge it.
  bool ping() override { return command(ps2::CmdSetScaling11); }

  /// DeviceAdded for a mouse.
  HIDEvent addedEvent() const override {
    const char* n = decoder_.id() == ps2::MouseIdFiveButton ? "PS/2 mouse 5 buttons"
                    : decoder_.id() == ps2::MouseIdWheel    ? "PS/2 wheel mouse"
                                                            : "PS/2 mouse";
    return HIDEvent::makeDeviceAdded(Transport::PS2, KindMouse, 0, 0, n, 0);
  }

 private:
  PS2MouseDecoder decoder_;
  bool extensions_ = true;
  bool initializing_ = false;
  bool pendingBat_ = false;
  uint8_t rate_ = 100;

  void feed(uint8_t b) {
    HIDEvent e;
    if (decoder_.add(b, e, 0)) emit(e);
  }

  bool setRate(uint8_t r) { return command(ps2::CmdSetSampleRate, true) && command(r, true); }

  int getId() {
    if (!command(ps2::CmdGetId, true)) return -1;
    return readByte(25);
  }

  bool configure() {
    pendingBat_ = false;
    decoder_.setId(ps2::MouseIdStandard);
    if (!resetDevice()) return false;
    readByte(100);  // device id after the self test (0x00)
    uint8_t id = ps2::MouseIdStandard;
    if (extensions_) {
      // magic sample rate sequences: 200, 100, 80 enables the wheel; 200, 200, 80 buttons 4 and 5
      if (setRate(200) && setRate(100) && setRate(80) && getId() == ps2::MouseIdWheel) {
        id = ps2::MouseIdWheel;
        if (setRate(200) && setRate(200) && setRate(80) && getId() == ps2::MouseIdFiveButton)
          id = ps2::MouseIdFiveButton;
      }
    }
    if (!setRate(rate_)) return false;
    if (!command(ps2::CmdEnableReporting, true)) return false;
    decoder_.setId(id);
    link_->clear();
    return true;
  }
};

}  // namespace thid
