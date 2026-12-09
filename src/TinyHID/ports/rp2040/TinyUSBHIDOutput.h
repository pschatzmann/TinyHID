#pragma once
/**
 * @file TinyUSBHIDOutput.h
 * @brief USB HID device with Adafruit TinyUSB (RP2040/RP2350; also other Adafruit TinyUSB targets).
 *
 * arduino-pico board setting: "USB Stack: Adafruit TinyUSB".
 */
#include <Adafruit_TinyUSB.h>

#include "../../core/Logger.h"
#include "../../core/ReportOutput.h"

namespace thid {

/**
 * @brief The board appears to the PC as a USB keyboard/mouse/consumer/gamepad device.
 * Select the descriptor parts with the constructor or setParts() before begin().
 */
class TinyUSBHIDOutput : public ReportOutput {
 public:
  /// USB HID device with the product name `name` and the selected descriptor parts.
  explicit TinyUSBHIDOutput(const char* name = "TinyHID", uint8_t parts = PartKeyboardMouse) : product_(name) {
    setParts(parts);
  }

  /// USB vendor and product id (call before begin(); default: those of the board).
  void setVidPid(uint16_t vid, uint16_t pid) {
    vid_ = vid;
    pid_ = pid;
  }

  /// Starts the USB HID device.
  bool begin() override {
    if (!TinyUSBDevice.isInitialized()) TinyUSBDevice.begin(0);
    if (product_) TinyUSBDevice.setProductDescriptor(product_);
    if (vid_) TinyUSBDevice.setID(vid_, pid_);
    descLen_ = descriptor(desc_, sizeof(desc_));
    hid_.setReportDescriptor(desc_, (uint16_t)descLen_);
    hid_.setPollInterval(2);
    bool ok = hid_.begin();
    // already enumerated (e.g. as serial port): enumerate again with the HID interface
    if (TinyUSBDevice.mounted()) {
      TinyUSBDevice.detach();
      delay(10);
      TinyUSBDevice.attach();
    }
    return ok;
  }

  /// True when the host has configured the device.
  bool isConnected() const override { return TinyUSBDevice.mounted(); }
  /// Returns "usb-hid".
  const char* name() const override { return "usb-hid"; }

 protected:
  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    if (!TinyUSBDevice.mounted()) return false;
    if (TinyUSBDevice.suspended()) TinyUSBDevice.remoteWakeup();
    uint32_t start = millis();
    while (!hid_.ready()) {  // previous report still in transfer
      if (millis() - start > 20) return false;
      yield();
    }
    return hid_.sendReport(id, data, (uint8_t)len);
  }

 private:
  Adafruit_USBD_HID hid_;
  const char* product_;
  uint16_t vid_ = 0, pid_ = 0;
  uint8_t desc_[kMaxReportDescriptorSize];
  size_t descLen_ = 0;
};

}  // namespace thid
