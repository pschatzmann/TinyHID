#pragma once
/**
 * @file Esp32USBHIDOutput.h
 * @brief USB HID device on ESP32-S2/S3/P4 with the USB library of arduino-esp32.
 *
 * Board setting: "USB Mode: USB-OTG (TinyUSB)".
 */
#include "USB.h"
#include "USBHID.h"

#include "../../core/Logger.h"
#include "../../core/ReportOutput.h"

namespace thid {

/**
 * @brief The board appears to the PC as a USB keyboard/mouse/consumer/gamepad device.
 *
 * Call begin() (or HIDBridge::begin()) in setup(); it also starts the USB stack (USB.begin()).
 * The descriptor parts (setParts()) must be chosen before begin().
 */
class Esp32USBHIDOutput : public ReportOutput, private USBHIDDevice {
 public:
  /// USB HID device with the product name `name` and the selected descriptor parts.
  explicit Esp32USBHIDOutput(const char* name = "TinyHID", uint8_t parts = PartKeyboardMouse) : product_(name) {
    setParts(parts);
  }

  /// USB vendor and product id (call before begin(); default: those of the board).
  void setVidPid(uint16_t vid, uint16_t pid) {
    vid_ = vid;
    pid_ = pid;
  }

  /// Registers the HID device and starts USB.
  bool begin() override {
    static bool added = false;
    if (!added) {
      added = true;
      hid_.addDevice(this, (uint16_t)descriptorSize());
    }
    if (product_) USB.productName(product_);
    if (vid_) {
      USB.VID(vid_);
      USB.PID(pid_);
    }
    hid_.begin();
    return USB.begin();
  }

  /// True when the host has configured the device.
  bool isConnected() const override { return const_cast<USBHID&>(hid_).ready(); }
  /// Returns "usb-hid".
  const char* name() const override { return "usb-hid"; }

 protected:
  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    if (!hid_.ready()) return false;
    return hid_.SendReport(id, data, len);
  }

 private:
  USBHID hid_;
  const char* product_;
  uint16_t vid_ = 0, pid_ = 0;

  uint16_t _onGetDescriptor(uint8_t* buffer) override { return (uint16_t)descriptor(buffer, descriptorSize()); }
};

}  // namespace thid
