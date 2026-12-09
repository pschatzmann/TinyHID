#pragma once
/**
 * @file PS2KeyboardInput.h
 * @brief PS/2 keyboard as input: keys, modifiers and multimedia keys.
 */
#include "PS2Input.h"

namespace thid {

/**
 * @brief Reads a PS/2 keyboard (scan code set 2) and emits Keyboard and Consumer events.
 *
 * The keyboard is reset at start and whenever it is plugged in again. Caps Lock, Num Lock
 * and Scroll Lock switch the keyboard LEDs (setLocalLeds(false) turns that off, setLeds()
 * sets them directly).
 *
 * @code
 * PS2KeyboardInput keyboard(4, 5);  // clock GPIO 4, data GPIO 5
 * bridge.addInput(keyboard);
 * @endcode
 */
class PS2KeyboardInput : public PS2Input {
 public:
#if defined(ARDUINO)
  /// Keyboard on the given GPIOs (clock must support interrupts).
  PS2KeyboardInput(uint8_t clockPin, uint8_t dataPin) : PS2Input(clockPin, dataPin) {}
#endif
  /// Keyboard on an existing link.
  explicit PS2KeyboardInput(PS2Link& link) : PS2Input(link) {}

  /// Returns "ps2-keyboard".
  const char* name() const override { return "ps2-keyboard"; }

  /// Lock keys switch the keyboard LEDs (default true).
  void setLocalLeds(bool on) { localLeds_ = on; }
  /// Sets the LEDs (ps2::LedCaps, LedNum, LedScroll bits); sent in the next loop().
  void setLeds(uint8_t leds) {
    decoder_.setLeds(leds);
    ledsDirty_ = true;
  }
  /// Current LED state.
  uint8_t leds() const { return decoder_.leds(); }

 protected:
  /// Resets the keyboard and sets its LEDs.
  bool initDevice() override {
    decoder_.reset();
    if (!resetDevice()) return false;
    ledsDirty_ = true;
    return sendLeds();
  }

  /// Decodes scan codes; a self test result means the keyboard was plugged in again.
  void onByte(uint8_t b) override {
    if (b == ps2::BatOk && decoder_.idle()) {
      reinit_ = true;
      return;
    }
    if (ps2::isResponse(b) && decoder_.idle()) return;
    HIDEvent ev[2];
    int n = decoder_.add(b, ev, 0);
    for (int i = 0; i < n; i++) emit(ev[i]);
    if (decoder_.takeLedsChanged() && localLeds_) ledsDirty_ = true;
  }

  /// Echo command: the keyboard answers with 0xEE.
  bool ping() override {
    if (!link_->write(ps2::CmdEcho)) return false;
    while (true) {
      int r = readByte(25);
      if (r < 0) return false;
      if (r == ps2::CmdEcho) return true;
      onByte((uint8_t)r);
    }
  }

  /// Sends changed LEDs.
  void idle() override {
    if (ledsDirty_) sendLeds();
  }

  /// DeviceAdded for a keyboard with multimedia keys.
  HIDEvent addedEvent() const override {
    return HIDEvent::makeDeviceAdded(Transport::PS2, KindKeyboard | KindConsumer, 0, 0, "PS/2 keyboard", 0);
  }

 private:
  PS2KeyboardDecoder decoder_;
  bool localLeds_ = true;
  bool ledsDirty_ = false;

  bool sendLeds() {
    ledsDirty_ = false;
    return command(ps2::CmdSetLeds) && command(decoder_.leds());
  }
};

}  // namespace thid
