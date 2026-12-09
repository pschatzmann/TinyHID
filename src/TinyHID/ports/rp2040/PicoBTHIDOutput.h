#pragma once
/**
 * @file PicoBTHIDOutput.h
 * @brief Bluetooth Classic (PicoBTHIDOutput) and BLE (PicoBLEHIDOutput) HID device on the
 * Pico W / Pico 2 W (arduino-pico HID_Bluetooth).
 *
 * Board setting: "IP/Bluetooth Stack: IPv4 + Bluetooth".
 */
#include <PicoBluetoothBLEHID.h>
#include <PicoBluetoothHID.h>

#include "../../core/Logger.h"
#include "../../core/ReportOutput.h"

namespace thid {

/**
 * @brief Common implementation of PicoBTHIDOutput and PicoBLEHIDOutput: use one of those.
 *
 * Sending waits until the report is out (BTstack "can send now"). Cannot be combined with
 * PicoBTHIDInput or PicoBLEHIDInput (both need the Bluetooth stack in different roles).
 */
class PicoBluetoothHIDOutput : public ReportOutput {
 public:
  /// Starts the Bluetooth HID device.
  bool begin() override {
    descLen_ = descriptor(desc_, sizeof(desc_));
    bool ok;
    if (ble_) {
      ok = PicoBluetoothBLEHID.startHID(name_, name_, 0x03C0, desc_, (uint16_t)descLen_);
    } else {
      // class of device: peripheral, keyboard + pointing device; SDP subclass 0xC0 (combo)
      ok = PicoBluetoothHID.startHID(name_, name_, 0x25C0, 0xC0, desc_, (uint16_t)descLen_);
    }
    THID_LOGGER.info("bt-hid: %s device '%s' %s", ble_ ? "BLE" : "Classic", name_, ok ? "started" : "failed");
    return ok;
  }

  /// True while a host is connected.
  bool isConnected() const override {
    return ble_ ? PicoBluetoothBLEHID.connected() : PicoBluetoothHID.connected();
  }
  /// Returns "ble-hid" or "bt-hid".
  const char* name() const override { return ble_ ? "ble-hid" : "bt-hid"; }

 protected:
  /// Device `name` with the selected descriptor parts; BLE if `ble` is true, else Classic.
  PicoBluetoothHIDOutput(bool ble, const char* name, uint8_t parts) : ble_(ble), name_(name) { setParts(parts); }

  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    if (!isConnected() || len > sizeof(buf_) - 1) return false;
    if (ble_) {
      buf_[0] = id;
      memcpy(buf_ + 1, data, len);
      return PicoBluetoothBLEHID.send(buf_, (int)len + 1);
    }
    memcpy(buf_, data, len);
    return PicoBluetoothHID.send(id, buf_, (int)len);
  }

 private:
  bool ble_;
  const char* name_;
  uint8_t desc_[kMaxReportDescriptorSize];
  size_t descLen_ = 0;
  uint8_t buf_[THID_RAW_MAX + 1];
};

/// The Pico W appears as a Bluetooth Classic keyboard/mouse/consumer/gamepad device.
class PicoBTHIDOutput : public PicoBluetoothHIDOutput {
 public:
  /// Bluetooth Classic HID device `name` with the selected descriptor parts.
  explicit PicoBTHIDOutput(const char* name = "TinyHID", uint8_t parts = PartKeyboardMouse)
      : PicoBluetoothHIDOutput(false, name, parts) {}
};

/// The Pico W appears as a BLE keyboard/mouse/consumer/gamepad device.
class PicoBLEHIDOutput : public PicoBluetoothHIDOutput {
 public:
  /// BLE HID device `name` with the selected descriptor parts.
  explicit PicoBLEHIDOutput(const char* name = "TinyHID", uint8_t parts = PartKeyboardMouse)
      : PicoBluetoothHIDOutput(true, name, parts) {}
};

}  // namespace thid
