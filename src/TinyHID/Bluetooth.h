#pragma once
/**
 * @file Bluetooth.h
 * @brief BTHIDInput and BTHIDOutput: Bluetooth Classic HID host and device.
 *
 * | Platform | BTHIDInput | BTHIDOutput |
 * |---|---|---|
 * | ESP32 (ESP-IDF build, see examples/idf-classic-bt) | IdfBTHIDInput | IdfBTHIDOutput |
 * | Pico W / Pico 2 W | PicoBTHIDInput | PicoBTHIDOutput |
 * | Linux | – (pair with BlueZ, use LinuxMatchInput) | – |
 *
 * Constructors: `BTHIDInput(name)` and `BTHIDOutput(name, parts)`. On a platform without
 * Bluetooth Classic HID, creating one of them stops the compilation with an explanation.
 */
#include "../TinyHID.h"
#include "core/Unsupported.h"

#if THID_PLATFORM_ESP32
#include "sdkconfig.h"
#if defined(CONFIG_BT_HID_HOST_ENABLED)
#include "ports/esp32/IdfBTHIDInput.h"
namespace thid {
/// Bluetooth Classic HID host: IdfBTHIDInput.
using BTHIDInput = IdfBTHIDInput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED(BTHIDInput, "needs the original ESP32 and an ESP-IDF build with CONFIG_BT_HID_HOST_ENABLED (see examples/idf-classic-bt)");
}  // namespace thid
#endif
#if defined(CONFIG_BT_HID_DEVICE_ENABLED)
#include "ports/esp32/IdfBTHIDOutput.h"
namespace thid {
/// Bluetooth Classic HID device: IdfBTHIDOutput.
using BTHIDOutput = IdfBTHIDOutput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED(BTHIDOutput, "needs the original ESP32 and an ESP-IDF build with CONFIG_BT_HID_DEVICE_ENABLED (see examples/idf-classic-bt)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(THID_TINYUSB_INCLUDED)
#error "TinyHID/Bluetooth.h and TinyHID/USB.h cannot be included in the same file on RP2040 (BTstack and TinyUSB both define hid_report_type_t): put the Bluetooth object in its own .cpp file (see examples/bt-to-usb)"
#endif
#if defined(PICO_CYW43_SUPPORTED) && defined(ENABLE_CLASSIC)
#define THID_PICO_BT_INCLUDED 1
#include "ports/rp2040/PicoBTHIDInput.h"
#include "ports/rp2040/PicoBTHIDOutput.h"
namespace thid {
/// Bluetooth Classic HID host: PicoBTHIDInput.
using BTHIDInput = PicoBTHIDInput;
/// Bluetooth Classic HID device: PicoBTHIDOutput.
using BTHIDOutput = PicoBTHIDOutput;
}  // namespace thid
#elif defined(PICO_CYW43_SUPPORTED)
namespace thid {
THID_UNSUPPORTED(BTHIDInput, "select the board setting \"IP/Bluetooth Stack: IPv4 + Bluetooth\"");
THID_UNSUPPORTED(BTHIDOutput, "select the board setting \"IP/Bluetooth Stack: IPv4 + Bluetooth\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED(BTHIDInput, "needs a board with Bluetooth (Pico W, Pico 2 W)");
THID_UNSUPPORTED(BTHIDOutput, "needs a board with Bluetooth (Pico W, Pico 2 W)");
}  // namespace thid
#endif

#elif THID_PLATFORM_LINUX
namespace thid {
THID_UNSUPPORTED(BTHIDInput, "not available on Linux: pair the device with BlueZ and use LinuxMatchInput");
THID_UNSUPPORTED(BTHIDOutput, "Bluetooth Classic HID output is not supported on Linux");
}  // namespace thid

#else
namespace thid {
THID_UNSUPPORTED(BTHIDInput, "Bluetooth Classic is not supported on this platform");
THID_UNSUPPORTED(BTHIDOutput, "Bluetooth Classic is not supported on this platform");
}  // namespace thid
#endif
