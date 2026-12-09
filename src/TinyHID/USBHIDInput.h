#pragma once
/**
 * @file USBHIDInput.h
 * @brief USBHIDInput: USB host for keyboards, mice and gamepads, with the implementation for the current board.
 *
 * | Platform | Implementation |
 * |---|---|
 * | ESP32-S2, S3, P4 ("USB Mode: USB-OTG (TinyUSB)") | Esp32USBHIDInput |
 * | RP2040 / RP2350 ("USB Stack: Adafruit TinyUSB") | TinyUSBHIDInput |
 * | Linux | – (use LinuxMatchInput) |
 * | ESP32, C3, C6, H2 | – (use CH9350Input) |
 *
 * Constructor: `USBHIDInput()`. Where it is not available, creating a USBHIDInput stops the compilation
 * with an explanation; including this header alone is fine.
 *
 * On RP2040 this header defines the TinyUSB host callbacks: include it in only one file.
 */
#include "../TinyHID.h"
#include "core/Unsupported.h"

#if THID_PLATFORM_ESP32 && defined(ARDUINO)
#include "soc/soc_caps.h"
#if SOC_USB_OTG_SUPPORTED && ARDUINO_USB_MODE == 0
#include "ports/esp32/Esp32USBHIDInput.h"
namespace thid {
/// USB host: Esp32USBHIDInput.
using USBHIDInput = Esp32USBHIDInput;
}  // namespace thid
#elif SOC_USB_OTG_SUPPORTED
namespace thid {
THID_UNSUPPORTED_INPUT(USBHIDInput, "select the board setting \"USB Mode: USB-OTG (TinyUSB)\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_INPUT(USBHIDInput, "this ESP32 has no USB-OTG port: use a CH9350 module (CH9350Input)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(USE_TINYUSB)
#if defined(THID_PICO_BT_HOST_INCLUDED) || defined(THID_PICO_BT_DEVICE_INCLUDED)
#error "On RP2040 a USB class (TinyUSB) cannot be in the same file as a Bluetooth/BLE class (BTstack): put the Bluetooth object in its own .cpp file (see examples/bt-to-usb)"
#endif
#define THID_TINYUSB_INCLUDED 1
#include "ports/rp2040/TinyUSBHIDInput.h"
namespace thid {
/// USB host: TinyUSBHIDInput.
using USBHIDInput = TinyUSBHIDInput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_INPUT(USBHIDInput, "select the board setting \"USB Stack: Adafruit TinyUSB\"");
}  // namespace thid
#endif

#elif THID_PLATFORM_LINUX
namespace thid {
THID_UNSUPPORTED_INPUT(USBHIDInput, "not available on Linux: use LinuxMatchInput, LinuxEvdevInput or LinuxHidrawInput");
}  // namespace thid

#else
namespace thid {
THID_UNSUPPORTED_INPUT(USBHIDInput, "USB is not supported on this platform");
}  // namespace thid
#endif
