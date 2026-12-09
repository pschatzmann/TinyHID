#pragma once
/**
 * @file BLE.h
 * @brief BLEHIDInput and BLEHIDOutput: BLE HID host and device on every platform that has one.
 *
 * | Platform | BLEHIDInput | BLEHIDOutput |
 * |---|---|---|
 * | ESP32, S3, C3, C6, H2 | NimBLEHIDInput | NimBLEHIDOutput |
 * | Pico W / Pico 2 W | PicoBLEHIDInput | PicoBLEHIDOutput |
 * | Linux | – (pair with BlueZ, use LinuxMatchInput) | LinuxBLEHIDOutput (needs libdbus) |
 *
 * Constructors: `BLEHIDInput(name)` and `BLEHIDOutput(name, parts)`. On a platform without
 * BLE, creating one of them stops the compilation with an explanation.
 */
#include "../TinyHID.h"
#include "core/Unsupported.h"

#if THID_PLATFORM_ESP32
#include "sdkconfig.h"
#if CONFIG_BT_ENABLED
#include "ports/esp32/NimBLEHIDInput.h"
#include "ports/esp32/NimBLEHIDOutput.h"
namespace thid {
/// BLE HID host: NimBLEHIDInput.
using BLEHIDInput = NimBLEHIDInput;
/// BLE HID device: NimBLEHIDOutput.
using BLEHIDOutput = NimBLEHIDOutput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED(BLEHIDInput, "this ESP32 has no Bluetooth (ESP32-S2, ESP32-P4)");
THID_UNSUPPORTED(BLEHIDOutput, "this ESP32 has no Bluetooth (ESP32-S2, ESP32-P4)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(THID_TINYUSB_INCLUDED)
#error "TinyHID/BLE.h and TinyHID/USB.h cannot be included in the same file on RP2040 (BTstack and TinyUSB both define hid_report_type_t): put the BLE object in its own .cpp file (see examples/bt-to-usb)"
#endif
#if defined(PICO_CYW43_SUPPORTED) && defined(ENABLE_BLE)
#define THID_PICO_BT_INCLUDED 1
#include "ports/rp2040/PicoBLEHIDInput.h"
#include "ports/rp2040/PicoBLEHIDOutput.h"
namespace thid {
/// BLE HID host: PicoBLEHIDInput.
using BLEHIDInput = PicoBLEHIDInput;
/// BLE HID device: PicoBLEHIDOutput.
using BLEHIDOutput = PicoBLEHIDOutput;
}  // namespace thid
#elif defined(PICO_CYW43_SUPPORTED)
namespace thid {
THID_UNSUPPORTED(BLEHIDInput, "select the board setting \"IP/Bluetooth Stack: IPv4 + Bluetooth\"");
THID_UNSUPPORTED(BLEHIDOutput, "select the board setting \"IP/Bluetooth Stack: IPv4 + Bluetooth\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED(BLEHIDInput, "needs a board with Bluetooth (Pico W, Pico 2 W)");
THID_UNSUPPORTED(BLEHIDOutput, "needs a board with Bluetooth (Pico W, Pico 2 W)");
}  // namespace thid
#endif

#elif THID_PLATFORM_LINUX
namespace thid {
THID_UNSUPPORTED(BLEHIDInput, "not available on Linux: pair the device with BlueZ and use LinuxMatchInput");
}  // namespace thid
#if __has_include(<dbus/dbus.h>)
#include "linux/LinuxBLEHIDOutput.h"
namespace thid {
/// BLE HID device: LinuxBLEHIDOutput (BlueZ).
using BLEHIDOutput = LinuxBLEHIDOutput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED(BLEHIDOutput, "install libdbus-1-dev (LinuxBLEHIDOutput uses BlueZ over D-Bus)");
}  // namespace thid
#endif

#else
namespace thid {
THID_UNSUPPORTED(BLEHIDInput, "BLE is not supported on this platform");
THID_UNSUPPORTED(BLEHIDOutput, "BLE is not supported on this platform");
}  // namespace thid
#endif
