#pragma once
/**
 * @file BLEHIDOutput.h
 * @brief BLEHIDOutput: BLE HID device (the board appears as BLE keyboard/mouse), with the implementation for the current board.
 *
 * | Platform | Implementation |
 * |---|---|
 * | ESP32, S3, C3, C6, H2 | NimBLEHIDOutput |
 * | Pico W / Pico 2 W | PicoBLEHIDOutput |
 * | Arduino Mbed OS boards with ArduinoBLE (Nano 33 BLE ...) | ArduinoBLEHIDOutput |
 * | Linux | LinuxBLEHIDOutput (needs libdbus) |
 *
 * Constructor: `BLEHIDOutput(name, parts)`. Where it is not available, creating a BLEHIDOutput stops the compilation
 * with an explanation; including this header alone is fine.
 */
#include "../TinyHID.h"
#include "core/Unsupported.h"

#if THID_PLATFORM_ESP32
#include "sdkconfig.h"
#if CONFIG_BT_ENABLED
#include "ports/esp32/NimBLEHIDOutput.h"
namespace thid {
/// BLE HID device: NimBLEHIDOutput.
using BLEHIDOutput = NimBLEHIDOutput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(BLEHIDOutput, "this ESP32 has no Bluetooth (ESP32-S2, ESP32-P4)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(PICO_CYW43_SUPPORTED) && defined(ENABLE_BLE)
#if defined(THID_TINYUSB_INCLUDED) || defined(THID_PICO_BT_HOST_INCLUDED)
#error "On RP2040 a Bluetooth/BLE output cannot be in the same file as a USB class (TinyUSB) or a Bluetooth/BLE input: put it in its own .cpp file (see examples/bt-to-usb); a Bluetooth input and output cannot be used together"
#endif
#define THID_PICO_BT_DEVICE_INCLUDED 1
#include "ports/rp2040/PicoBLEHIDOutput.h"
namespace thid {
/// BLE HID device: PicoBLEHIDOutput.
using BLEHIDOutput = PicoBLEHIDOutput;
}  // namespace thid
#elif defined(PICO_CYW43_SUPPORTED)
namespace thid {
THID_UNSUPPORTED_OUTPUT(BLEHIDOutput, "select the board setting \"IP/Bluetooth Stack: IPv4 + Bluetooth\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(BLEHIDOutput, "needs a board with Bluetooth (Pico W, Pico 2 W)");
}  // namespace thid
#endif

#elif THID_PLATFORM_MBED
#include "ports/arduinoble/ArduinoBLEHIDOutput.h"  // needs the ArduinoBLE library
namespace thid {
/// BLE HID device: ArduinoBLEHIDOutput.
using BLEHIDOutput = ArduinoBLEHIDOutput;
}  // namespace thid

#elif THID_PLATFORM_LINUX
#if __has_include(<dbus/dbus.h>)
#include "linux/LinuxBLEHIDOutput.h"
namespace thid {
/// BLE HID device (BlueZ): LinuxBLEHIDOutput.
using BLEHIDOutput = LinuxBLEHIDOutput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(BLEHIDOutput, "install libdbus-1-dev (LinuxBLEHIDOutput uses BlueZ over D-Bus)");
}  // namespace thid
#endif

#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(BLEHIDOutput, "BLE is not supported on this platform");
}  // namespace thid
#endif
