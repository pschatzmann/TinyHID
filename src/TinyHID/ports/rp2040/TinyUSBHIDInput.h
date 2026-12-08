#pragma once
/**
 * @file TinyUSBHIDInput.h
 * @brief USB host for keyboards, mice and gamepads with Adafruit TinyUSB (RP2040/RP2350).
 *
 * Two variants:
 * - native USB port as host: arduino-pico "USB Stack: Adafruit TinyUSB Host (native)"
 *   (the USB connector then needs 5 V on VBUS, e.g. from an OTG adapter with power).
 * - second USB port on two GPIOs with Pico-PIO-USB: "USB Stack: Adafruit TinyUSB",
 *   install the Pico-PIO-USB library and call setPioPins() before begin(); the native
 *   port stays a USB device (e.g. for TinyUSBHIDOutput). Needs CPU speed 120 or 240 MHz.
 *
 * This header defines the TinyUSB host callbacks (tuh_hid_mount_cb ...): include it in only
 * one .cpp/.ino file, or define THID_NO_TINYUSB_HOST_CALLBACKS and forward the callbacks yourself.
 */
#include <Adafruit_TinyUSB.h>

#include "../../core/HIDInput.h"
#include "../../core/HIDReportParser.h"
#include "../../core/Logger.h"

#if __has_include("pio_usb.h")
#include "pio_usb.h"
#define THID_HAS_PIO_USB 1
#else
#define THID_HAS_PIO_USB 0
#endif

#ifndef THID_USB_HOST_INTERFACES
#define THID_USB_HOST_INTERFACES 4
#endif

namespace thid {

/**
 * @brief Receives the reports of up to THID_USB_HOST_INTERFACES HID interfaces.
 * The device number of an event is the interface slot.
 */
class TinyUSBHIDInput : public HIDInput {
 public:
  /// Creates the single USB host input.
  TinyUSBHIDInput() { instance() = this; }

  /// Uses Pico-PIO-USB on GPIO dp (D+) and dp+1 (D-) instead of the native port.
  void setPioPins(uint8_t dp) {
    pioDp_ = dp;
    usePio_ = true;
  }
  /// Also emit the report descriptors (Descriptor events) and reports (Raw events).
  void setRawEvents(bool on) { raw_ = on; }
  /**
   * @brief Run the USB host on the second core (recommended with Pico-PIO-USB): begin()/loop()
   * then leave it alone; call beginHost() in setup1() and task() in loop1().
   */
  void setSecondCore(bool on) { secondCore_ = on; }

  /// Starts the USB host (unless it runs on the second core).
  bool begin() override { return secondCore_ ? true : beginHost(); }

  /// Starts the USB host (called by begin() unless setSecondCore(true)).
  bool beginHost() {
    tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT);
    if (usePio_) {
#if THID_HAS_PIO_USB
      pio_usb_configuration_t cfg = PIO_USB_DEFAULT_CONFIG;
      cfg.pin_dp = pioDp_;
      host_.configure_pio_usb(1, &cfg);
      return host_.begin(1);
#else
      THID_LOGGER.error("usb-host: install the Pico-PIO-USB library for setPioPins()");
      return false;
#endif
    }
    return host_.begin(0);
  }

  /// Runs the TinyUSB host stack (called by loop() unless setSecondCore(true)).
  void task() { host_.task(); }

  /// Runs the USB host and emits the events of the mounted devices.
  void loop() override {
    if (!secondCore_) host_.task();
    for (uint8_t i = 0; i < THID_USB_HOST_INTERFACES; i++) {
      Slot& s = slots_[i];
      if (s.added) {
        s.added = false;
        THID_LOGGER.info("usb-host: interface %u mounted %04x:%04x kinds %u", i, s.vid, s.pid, s.parser.kinds());
        emit(HIDEvent::makeDeviceAdded(Transport::USB, s.parser.kinds(), s.vid, s.pid, "USB HID", i));
        if (raw_) emitDescriptor(s.desc, s.descLen, i);
      }
      if (s.removed) {
        s.removed = false;
        THID_LOGGER.info("usb-host: interface %u removed", i);
        emit(HIDEvent::makeDeviceRemoved(i));
      }
    }
  }

  /// True while at least one HID interface is mounted.
  bool isConnected() const override {
    for (auto& s : slots_)
      if (s.used) return true;
    return false;
  }
  /// Returns "usb-host".
  const char* name() const override { return "usb-host"; }

  // ---- called from the TinyUSB callbacks
  /// Called by TinyUSB when a HID interface is mounted.
  void onMount(uint8_t addr, uint8_t inst, const uint8_t* desc, uint16_t len) {
    Slot* s = nullptr;
    uint8_t idx = 0;
    for (uint8_t i = 0; i < THID_USB_HOST_INTERFACES; i++)
      if (!slots_[i].used) {
        s = &slots_[i];
        idx = i;
        break;
      }
    if (!s) return;
    s->descLen = len > sizeof(s->desc) ? sizeof(s->desc) : len;
    memcpy(s->desc, desc, s->descLen);
    if (!s->parser.parse(s->desc, s->descLen)) {
      uint8_t proto = tuh_hid_interface_protocol(addr, inst);
      if (proto == HID_ITF_PROTOCOL_KEYBOARD) s->parser.setBootKeyboard();
      else if (proto == HID_ITF_PROTOCOL_MOUSE) s->parser.setBootMouse();
      else return;  // not a keyboard/mouse/gamepad
      tuh_hid_set_protocol(addr, inst, HID_PROTOCOL_BOOT);
    }
    tuh_vid_pid_get(addr, &s->vid, &s->pid);
    s->addr = addr;
    s->inst = inst;
    s->used = true;
    s->added = true;
    (void)idx;
    tuh_hid_receive_report(addr, inst);
  }

  /// Called by TinyUSB when a HID interface is removed.
  void onUnmount(uint8_t addr, uint8_t inst) {
    for (auto& s : slots_)
      if (s.used && s.addr == addr && s.inst == inst) {
        s.used = false;
        s.removed = true;
      }
  }

  /// Called by TinyUSB with a received report.
  void onReport(uint8_t addr, uint8_t inst, const uint8_t* report, uint16_t len) {
    for (uint8_t i = 0; i < THID_USB_HOST_INTERFACES; i++) {
      Slot& s = slots_[i];
      if (!s.used || s.addr != addr || s.inst != inst) continue;
      if (raw_) {
        if (s.parser.usesReportIds() && len > 0) emit(HIDEvent::makeRaw(report[0], report + 1, len - 1, i));
        else emit(HIDEvent::makeRaw(0, report, len, i));
      }
      HIDEvent ev[4];
      int n = s.parser.decode(report, len, ev, 4, i);
      for (int k = 0; k < n; k++) emit(ev[k]);
    }
    tuh_hid_receive_report(addr, inst);
  }

  /// The single instance (used by the TinyUSB callbacks).
  static TinyUSBHIDInput*& instance() {
    static TinyUSBHIDInput* self = nullptr;
    return self;
  }

 private:
  /// One mounted USB HID interface (filled in the TinyUSB callbacks, handled in loop()).
  struct Slot {
    volatile bool used = false, added = false, removed = false;
    uint8_t addr = 0, inst = 0;
    uint16_t vid = 0, pid = 0;
    HIDReportParser parser;
    uint8_t desc[THID_MAX_DESCRIPTOR];
    uint16_t descLen = 0;
  };
  Adafruit_USBH_Host host_;
  Slot slots_[THID_USB_HOST_INTERFACES];
  bool raw_ = false;
  bool usePio_ = false;
  bool secondCore_ = false;
  uint8_t pioDp_ = 16;
};

}  // namespace thid

#ifndef THID_NO_TINYUSB_HOST_CALLBACKS
extern "C" {
/// TinyUSB callback: forwards to TinyUSBHIDInput::onMount().
void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* desc_report, uint16_t desc_len) {
  if (thid::TinyUSBHIDInput::instance()) thid::TinyUSBHIDInput::instance()->onMount(dev_addr, instance, desc_report, desc_len);
}
/// TinyUSB callback: forwards to TinyUSBHIDInput::onUnmount().
void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
  if (thid::TinyUSBHIDInput::instance()) thid::TinyUSBHIDInput::instance()->onUnmount(dev_addr, instance);
}
/// TinyUSB callback: forwards to TinyUSBHIDInput::onReport().
void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len) {
  if (thid::TinyUSBHIDInput::instance()) thid::TinyUSBHIDInput::instance()->onReport(dev_addr, instance, report, len);
}
}
#endif
