#pragma once
/**
 * @file MbedUSBHIDOutput.h
 * @brief USB HID device with the USBHID library of the Arduino Mbed OS cores (Nano 33 BLE ...).
 */
#include <PluggableUSBHID.h>
#include "usb/usb_phy_api.h"

#include "../../core/Logger.h"
#include "../../core/ReportOutput.h"

namespace thid {

/**
 * @brief The board appears to the PC as a USB keyboard/mouse/consumer/gamepad device, next to
 * the USB serial port.
 *
 * The HID interface is registered when the object is created, and the core enumerates the USB
 * device before setup(), so create the object globally and select the parts in the constructor.
 * The USB product name is the board name of the Mbed core; `name` is only used in the logs.
 */
class MbedUSBHIDOutput : public ReportOutput {
 public:
  /// USB HID device with the selected descriptor parts.
  explicit MbedUSBHIDOutput(const char* name = "TinyHID", uint8_t parts = PartKeyboardMouse)
      : name_(name), hid_(*this) {
    setParts(parts);
  }

  /// Checks the descriptor; enumerates again if the parts were changed after the enumeration.
  bool begin() override {
    if (descriptorSize() > kMaxReportDescriptorSize) return false;
    if (hid_.builtParts() != parts() && hid_.configured()) {
      THID_LOGGER.info("%s: parts changed, enumerating again", name_);
      PluggableUSBD().disconnect();
      delay(10);
      PluggableUSBD().connect();
    }
    return true;
  }

  /// True when the host has configured the device.
  bool isConnected() const override { return const_cast<Hid&>(hid_).configured(); }
  /// Returns "usb-hid".
  const char* name() const override { return "usb-hid"; }

 protected:
  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    if (!hid_.configured() || len + 1 > MAX_HID_REPORT_SIZE) return false;
    HID_REPORT r;
    r.data[0] = id;
    memcpy(r.data + 1, data, len);
    r.length = (uint32_t)(len + 1);
    uint32_t start = millis();
    while (!hid_.send_nb(&r)) {  // previous report still in transfer
      if (millis() - start > 20 || !hid_.configured()) return false;
      yield();
    }
    return true;
  }

 private:
  /// USBHID with the report descriptor of the selected parts.
  class Hid : public arduino::USBHID {
   public:
    explicit Hid(MbedUSBHIDOutput& out) : USBHID(get_usb_phy(), 0, 0, 0, 0, 0), out_(out) {}
    bool configured() { return USBHID::configured(); }
    uint8_t builtParts() const { return builtParts_; }

   protected:
    const uint8_t* report_desc() override {
      if (len_ == 0 || builtParts_ != out_.parts()) {
        builtParts_ = out_.parts();
        len_ = out_.descriptor(desc_, sizeof(desc_));
      }
      reportLength = (uint16_t)len_;
      return desc_;
    }

   private:
    MbedUSBHIDOutput& out_;
    uint8_t desc_[kMaxReportDescriptorSize];
    size_t len_ = 0;
    uint8_t builtParts_ = 0;
  };

  const char* name_;
  Hid hid_;
};

}  // namespace thid
