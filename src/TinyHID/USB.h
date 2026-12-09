#pragma once
/**
 * @file USB.h
 * @brief USBHIDInput and USBHIDOutput: USB host for keyboards and mice, and USB HID device.
 *
 * | Platform | USBHIDInput (host) | USBHIDOutput (device) |
 * |---|---|---|
 * | ESP32-S2, S3, P4 ("USB Mode: USB-OTG (TinyUSB)") | Esp32USBHIDInput | Esp32USBHIDOutput |
 * | RP2040 / RP2350 ("USB Stack: Adafruit TinyUSB") | TinyUSBHIDInput | TinyUSBHIDOutput |
 * | Linux | – (use LinuxMatchInput) | LinuxUHIDOutput (virtual device via /dev/uhid) |
 * | ESP32, C3, C6, H2 | – (use CH9350Input) | – (use CH9350Output) |
 *
 * Constructors: `USBHIDInput()` and `USBHIDOutput(name, parts)`. On a platform without USB,
 * creating one of them stops the compilation with an explanation.
 *
 * On RP2040 this header defines the TinyUSB host callbacks: include it in only one file.
 */
#include "../TinyHID.h"
#include "core/Unsupported.h"

#if THID_PLATFORM_ESP32 && defined(ARDUINO)
#include "soc/soc_caps.h"
#if SOC_USB_OTG_SUPPORTED && ARDUINO_USB_MODE == 0
#include "ports/esp32/Esp32USBHIDInput.h"
#include "ports/esp32/Esp32USBHIDOutput.h"
namespace thid {
/// USB host for keyboards, mice and gamepads: Esp32USBHIDInput.
using USBHIDInput = Esp32USBHIDInput;
/// USB HID device: Esp32USBHIDOutput.
using USBHIDOutput = Esp32USBHIDOutput;
}  // namespace thid
#elif SOC_USB_OTG_SUPPORTED
namespace thid {
THID_UNSUPPORTED(USBHIDInput, "select the board setting \"USB Mode: USB-OTG (TinyUSB)\"");
THID_UNSUPPORTED(USBHIDOutput, "select the board setting \"USB Mode: USB-OTG (TinyUSB)\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED(USBHIDInput, "this ESP32 has no USB-OTG port: use a CH9350 module (CH9350Input)");
THID_UNSUPPORTED(USBHIDOutput, "this ESP32 has no USB-OTG port: use a CH9350 module (CH9350Output)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(THID_PICO_BT_INCLUDED)
#error "TinyHID/USB.h and TinyHID/BLE.h or TinyHID/Bluetooth.h cannot be included in the same file on RP2040 (TinyUSB and BTstack both define hid_report_type_t): put the Bluetooth object in its own .cpp file (see examples/bt-to-usb)"
#endif
#if defined(USE_TINYUSB)
#define THID_TINYUSB_INCLUDED 1
#include "ports/rp2040/TinyUSBHIDInput.h"
#include "ports/rp2040/TinyUSBHIDOutput.h"
namespace thid {
/// USB host for keyboards, mice and gamepads: TinyUSBHIDInput (native port or Pico-PIO-USB).
using USBHIDInput = TinyUSBHIDInput;
/// USB HID device: TinyUSBHIDOutput.
using USBHIDOutput = TinyUSBHIDOutput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED(USBHIDInput, "select the board setting \"USB Stack: Adafruit TinyUSB\"");
THID_UNSUPPORTED(USBHIDOutput, "select the board setting \"USB Stack: Adafruit TinyUSB\"");
}  // namespace thid
#endif

#elif THID_PLATFORM_LINUX
#include "linux/LinuxUHIDOutput.h"
namespace thid {
THID_UNSUPPORTED(USBHIDInput, "not available on Linux: use LinuxMatchInput, LinuxEvdevInput or LinuxHidrawInput");
/// Virtual USB HID device: LinuxUHIDOutput.
using USBHIDOutput = LinuxUHIDOutput;
}  // namespace thid

#else
namespace thid {
THID_UNSUPPORTED(USBHIDInput, "USB is not supported on this platform");
THID_UNSUPPORTED(USBHIDOutput, "USB is not supported on this platform");
}  // namespace thid
#endif
