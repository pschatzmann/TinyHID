#pragma once
/**
 * @file USBHIDOutput.h
 * @brief USBHIDOutput: USB HID device (the board appears as USB keyboard/mouse), with the implementation for the current board.
 *
 * | Platform | Implementation |
 * |---|---|
 * | ESP32-S2, S3, P4 ("USB Mode: USB-OTG (TinyUSB)") | Esp32USBHIDOutput |
 * | RP2040 / RP2350 ("USB Stack: Adafruit TinyUSB") | TinyUSBHIDOutput |
 * | Arduino Mbed OS boards (Nano 33 BLE ...) | MbedUSBHIDOutput |
 * | Linux | LinuxUHIDOutput (virtual device via /dev/uhid) |
 * | ESP32, C3, C6, H2 | – (use CH9350Output) |
 *
 * Constructor: `USBHIDOutput(name, parts)`. Where it is not available, creating a USBHIDOutput stops the compilation
 * with an explanation; including this header alone is fine.
 */
#include "../TinyHID.h"
#include "core/Unsupported.h"

#if THID_PLATFORM_ESP32 && defined(ARDUINO)
#include "soc/soc_caps.h"
#if SOC_USB_OTG_SUPPORTED && ARDUINO_USB_MODE == 0
#include "ports/esp32/Esp32USBHIDOutput.h"
namespace thid {
/// USB HID device: Esp32USBHIDOutput.
using USBHIDOutput = Esp32USBHIDOutput;
}  // namespace thid
#elif SOC_USB_OTG_SUPPORTED
namespace thid {
THID_UNSUPPORTED_OUTPUT(USBHIDOutput, "select the board setting \"USB Mode: USB-OTG (TinyUSB)\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(USBHIDOutput, "this ESP32 has no USB-OTG port: use a CH9350 module (CH9350Output)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(USE_TINYUSB)
#if defined(THID_PICO_BT_HOST_INCLUDED) || defined(THID_PICO_BT_DEVICE_INCLUDED)
#error "On RP2040 a USB class (TinyUSB) cannot be in the same file as a Bluetooth/BLE class (BTstack): put the Bluetooth object in its own .cpp file (see examples/bt-to-usb)"
#endif
#define THID_TINYUSB_INCLUDED 1
#include "ports/rp2040/TinyUSBHIDOutput.h"
namespace thid {
/// USB HID device: TinyUSBHIDOutput.
using USBHIDOutput = TinyUSBHIDOutput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(USBHIDOutput, "select the board setting \"USB Stack: Adafruit TinyUSB\"");
}  // namespace thid
#endif

#elif THID_PLATFORM_MBED
#include "ports/mbed/MbedUSBHIDOutput.h"
namespace thid {
/// USB HID device: MbedUSBHIDOutput.
using USBHIDOutput = MbedUSBHIDOutput;
}  // namespace thid

#elif THID_PLATFORM_LINUX
#include "linux/LinuxUHIDOutput.h"
namespace thid {
/// Virtual USB HID device: LinuxUHIDOutput.
using USBHIDOutput = LinuxUHIDOutput;
}  // namespace thid

#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(USBHIDOutput, "USB is not supported on this platform");
}  // namespace thid
#endif
