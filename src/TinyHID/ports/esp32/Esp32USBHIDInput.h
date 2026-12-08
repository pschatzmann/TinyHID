#pragma once
/**
 * @file Esp32USBHIDInput.h
 * @brief USB host for keyboards, mice and gamepads on ESP32-S2/S3/P4 (arduino-esp32 3.3 USB host).
 *
 * Board setting: "USB Mode: USB-OTG (TinyUSB)". The OTG port is then a host port: it needs
 * 5 V on VBUS (e.g. an OTG adapter with power, or the USB-OTG board's host connector),
 * and cannot be a USB device at the same time.
 */
#include <USBHost.h>
#include <USBHostHID.h>

#include "tusb.h"

#include "../../core/HIDInput.h"
#include "../../core/HIDReportParser.h"
#include "../../core/Logger.h"

#ifndef THID_USB_HOST_INTERFACES
#define THID_USB_HOST_INTERFACES 4
#endif

namespace thid {

/**
 * @brief Receives the reports of all HID interfaces (up to THID_USB_HOST_INTERFACES,
 * hubs supported by the core) and converts them with HIDReportParser.
 * The device number of an event is the interface slot.
 */
class Esp32USBHIDInput : public HIDInput {
 public:
  /// Also emit the report descriptors (Descriptor events) and reports (Raw events).
  void setRawEvents(bool on) { raw_ = on; }

  /// Starts the USB host.
  bool begin() override {
    for (uint8_t i = 0; i < THID_USB_HOST_INTERFACES; i++) {
      handlers_[i].owner = this;
      handlers_[i].slot = i;
      USBHostHID.addDevice(&handlers_[i]);
    }
    bool ok = USBHost.begin();
    if (!ok) THID_LOGGER.error("usb-host: start failed");
    return ok;
  }

  /// Runs the USB host and emits the events of the mounted devices.
  void loop() override {
    USBHost.task();
    for (auto& h : handlers_) {
      if (h.added) {
        h.added = false;
        THID_LOGGER.info("usb-host: interface %u mounted, kinds %u, %u byte descriptor", h.slot, h.parser.kinds(),
                        h.descLen);
        emit(HIDEvent::makeDeviceAdded(Transport::USB, h.parser.kinds(), 0, 0, "USB HID", h.slot));
        if (raw_) emitDescriptor(h.desc, h.descLen, h.slot);
      }
      if (h.removed) {
        h.removed = false;
        THID_LOGGER.info("usb-host: interface %u removed", h.slot);
        emit(HIDEvent::makeDeviceRemoved(h.slot));
      }
    }
  }

  /// True while at least one HID interface is mounted.
  bool isConnected() const override {
    for (auto& h : handlers_)
      if (h.active) return true;
    return false;
  }
  /// Returns "usb-host".
  const char* name() const override { return "usb-host"; }

 private:
  /// Handler for one HID interface (callbacks come from the USB host task).
  struct Handler : public USBHostHIDDevice {
    Esp32USBHIDInput* owner = nullptr;
    uint8_t slot = 0;
    HIDReportParser parser;
    uint8_t desc[THID_MAX_DESCRIPTOR];
    uint16_t descLen = 0;
    volatile bool added = false, removed = false, active = false;

    /// Takes a HID interface whose descriptor can be decoded.
    bool claim(uint8_t addr, uint8_t idx, uint8_t protocol, const uint8_t* d, uint16_t len) override {
      if (active || !bindHidInterface(addr, idx)) return false;
      descLen = len > sizeof(desc) ? sizeof(desc) : len;
      memcpy(desc, d, descLen);
      if (parser.parse(desc, descLen)) {
        // TinyUSB enumerates boot capable devices in boot protocol: switch to the descriptor layout
        if (tuh_hid_get_protocol(addr, idx) != HID_PROTOCOL_REPORT) tuh_hid_set_protocol(addr, idx, HID_PROTOCOL_REPORT);
      } else if (protocol == HID_ITF_PROTOCOL_KEYBOARD) {
        parser.setBootKeyboard();
      } else if (protocol == HID_ITF_PROTOCOL_MOUSE) {
        parser.setBootMouse();
      }
      if (!parser.valid()) {  // e.g. a vendor interface: leave it to other handlers
        clearHidInterfaceBinding();
        return false;
      }
      active = true;
      added = true;
      return true;
    }
    /// Called when the interface is removed.
    void onUnmount(uint8_t, uint8_t) override {
      clearHidInterfaceBinding();
      active = false;
      removed = true;
    }
    /// Decodes a received report and emits the events.
    void onReport(uint8_t, uint8_t, const uint8_t* report, uint16_t len) override {
      if (owner->raw_) {
        if (parser.usesReportIds() && len > 0) owner->emit(HIDEvent::makeRaw(report[0], report + 1, len - 1, slot));
        else owner->emit(HIDEvent::makeRaw(0, report, len, slot));
      }
      HIDEvent ev[4];
      int n = parser.decode(report, len, ev, 4, slot);
      for (int i = 0; i < n; i++) owner->emit(ev[i]);
    }
  };

  Handler handlers_[THID_USB_HOST_INTERFACES];
  bool raw_ = false;
};

}  // namespace thid
