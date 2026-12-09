#pragma once
/**
 * @file PicoBTHIDInput.h
 * @brief Bluetooth Classic (PicoBTHIDInput) and BLE (PicoBLEHIDInput) keyboards, mice, remotes
 * and gamepads on the Pico W / Pico 2 W
 * via the BluetoothHIDMaster library of arduino-pico (BTstack).
 *
 * Board setting: "IP/Bluetooth Stack: IPv4 + Bluetooth".
 */
#include <BluetoothHIDMaster.h>

#include "../../core/HIDInput.h"
#include "../../core/HIDReportParser.h"
#include "../../core/Logger.h"

namespace thid {

/**
 * @brief Common implementation of PicoBTHIDInput and PicoBLEHIDInput: use one of those.
 *
 * Connects to one Bluetooth HID device and converts its callbacks into events.
 *
 * Limits of BluetoothHIDMaster: one device at a time; connecting scans for a few seconds
 * (blocking, done in loop() while not connected) and clears the stored pairing, so put the
 * device into pairing mode when the board starts. Gamepad axes are scaled assuming
 * 8 bit (0..255) or 16 bit (0..65535) values; raw reports are not available.
 */
class PicoBluetoothHIDInput : public HIDInput {
 public:
  /// Time between connection attempts (ms).
  void setRetryInterval(uint32_t ms) { retryMs_ = ms; }

  /// Starts the Bluetooth HID host.
  bool begin() override {
    hid_.onKeyDown(onKeyDown, this);
    hid_.onKeyUp(onKeyUp, this);
    hid_.onMouseMove(onMouseMove, this);
    hid_.onMouseButton(onMouseButton, this);
    hid_.onConsumerKeyDown(onConsumerDown, this);
    hid_.onConsumerKeyUp(onConsumerUp, this);
    hid_.onJoystick(onJoystick, this);
    if (ble_) hid_.begin(localName_);
    else hid_.begin();
    return true;
  }
  /// Stops the Bluetooth HID host.
  void end() override { hid_.end(); }

  /// Emits connect and disconnect events.
  void loop() override {
    bool c = hid_.connected();
    if (c != connected_) {
      connected_ = c;
      if (c) {
        THID_LOGGER.info("bt-in: connected");
        emit(HIDEvent::makeDeviceAdded(ble_ ? Transport::BLE : Transport::BTClassic, 0, 0, 0, "Bluetooth HID", 0));
      } else {
        THID_LOGGER.info("bt-in: disconnected");
        kb_ = KeyboardData{};
        buttons_ = 0;
        emit(HIDEvent::makeDeviceRemoved(0));
      }
    }
    if (!c && millis() - lastTry_ > retryMs_) {
      THID_LOGGER.info("bt-in: scanning for a HID device in pairing mode");
      if (ble_) hid_.connectBLE();
      else hid_.connectAny();
      lastTry_ = millis();
    }
  }

  /// True while a device is connected.
  bool isConnected() const override { return connected_; }
  /// Returns "ble-in" or "bt-in".
  const char* name() const override { return ble_ ? "ble-in" : "bt-in"; }

 protected:
  /// Host that appears as `name`; BLE if `ble` is true, else Bluetooth Classic.
  PicoBluetoothHIDInput(bool ble, const char* name) : ble_(ble), localName_(name) {}

 private:
  BluetoothHIDMaster hid_;
  bool ble_;
  const char* localName_;
  bool connected_ = false;
  uint32_t lastTry_ = 0;
  uint32_t retryMs_ = 2000;
  KeyboardData kb_{};
  uint8_t buttons_ = 0;

  void key(int usage, bool down) {
    if (usage >= 0xE0 && usage <= 0xE7) {
      uint8_t bit = (uint8_t)(1u << (usage - 0xE0));
      kb_.modifiers = down ? (kb_.modifiers | bit) : (kb_.modifiers & ~bit);
    } else {
      int idx = -1;
      for (int i = 0; i < 6; i++)
        if (kb_.keys[i] == usage) idx = i;
      if (down && idx < 0) {
        for (int i = 0; i < 6; i++)
          if (!kb_.keys[i]) {
            kb_.keys[i] = (uint8_t)usage;
            break;
          }
      } else if (!down && idx >= 0) {
        for (int i = idx; i < 5; i++) kb_.keys[i] = kb_.keys[i + 1];
        kb_.keys[5] = 0;
      }
    }
    emit(HIDEvent::makeKeyboard(kb_.modifiers, kb_.keys, 0));
  }

  static int16_t scale(int v) {
    if (v >= 0 && v <= 255) return HIDReportParser::scaleAxis(v, 0, 255);
    if (v >= 0 && v <= 65535) return HIDReportParser::scaleAxis(v, 0, 65535);
    return (int16_t)(v > 32767 ? 32767 : (v < -32767 ? -32767 : v));
  }

  // callbacks from BTstack
  static void onKeyDown(void* ref, int usage) { ((PicoBluetoothHIDInput*)ref)->key(usage, true); }
  static void onKeyUp(void* ref, int usage) { ((PicoBluetoothHIDInput*)ref)->key(usage, false); }
  static void onMouseMove(void* ref, int dx, int dy, int wheel) {
    auto* self = (PicoBluetoothHIDInput*)ref;
    if (dx || dy || wheel) self->emit(HIDEvent::makeMouse(self->buttons_, (int16_t)dx, (int16_t)dy, (int16_t)wheel));
  }
  static void onMouseButton(void* ref, int button, bool down) {
    auto* self = (PicoBluetoothHIDInput*)ref;
    if (button < 0 || button > 7) return;
    uint8_t bit = (uint8_t)(1u << button);
    self->buttons_ = down ? (self->buttons_ | bit) : (self->buttons_ & ~bit);
    self->emit(HIDEvent::makeMouse(self->buttons_, 0, 0));
  }
  static void onConsumerDown(void* ref, int usage) { ((PicoBluetoothHIDInput*)ref)->emit(HIDEvent::makeConsumer((uint16_t)usage)); }
  static void onConsumerUp(void* ref, int) { ((PicoBluetoothHIDInput*)ref)->emit(HIDEvent::makeConsumer(0)); }
  static void onJoystick(void* ref, int x, int y, int z, int rz, uint8_t hat, uint32_t buttons) {
    int16_t axes[6] = {scale(x), scale(y), scale(z), 0, 0, scale(rz)};
    ((PicoBluetoothHIDInput*)ref)->emit(HIDEvent::makeGamepad(axes, hat <= 7 ? hat : kHatCentered, buttons));
  }
};

/// Connects to one Bluetooth Classic keyboard, mouse, remote or gamepad.
class PicoBTHIDInput : public PicoBluetoothHIDInput {
 public:
  /// Bluetooth Classic host that appears as `name`.
  explicit PicoBTHIDInput(const char* name = "TinyHID") : PicoBluetoothHIDInput(false, name) {}
};

/// Connects to one BLE keyboard, mouse, remote or gamepad.
class PicoBLEHIDInput : public PicoBluetoothHIDInput {
 public:
  /// BLE host that appears as `name`.
  explicit PicoBLEHIDInput(const char* name = "TinyHID") : PicoBluetoothHIDInput(true, name) {}
};

}  // namespace thid
