#pragma once
/**
 * @file BLEHIDInput.h
 * @brief BLEHIDInput: BLE HID host (connects to BLE keyboards, mice ...), with the implementation for the current board.
 *
 * | Platform | Implementation |
 * |---|---|
 * | ESP32, S3, C3, C6, H2 | NimBLEHIDInput |
 * | Pico W / Pico 2 W | PicoBLEHIDInput |
 * | Linux | – (pair the device with BlueZ, use LinuxMatchInput) |
 *
 * Constructor: `BLEHIDInput(name)`. Where it is not available, creating a BLEHIDInput stops the compilation
 * with an explanation; including this header alone is fine.
 */
#include "../TinyHID.h"
#include "core/Unsupported.h"

#if THID_PLATFORM_ESP32
#include "sdkconfig.h"
#if CONFIG_BT_ENABLED
#include "ports/esp32/NimBLEHIDInput.h"
namespace thid {
/// BLE HID host: NimBLEHIDInput.
using BLEHIDInput = NimBLEHIDInput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_INPUT(BLEHIDInput, "this ESP32 has no Bluetooth (ESP32-S2, ESP32-P4)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(PICO_CYW43_SUPPORTED) && defined(ENABLE_BLE)
#if defined(THID_TINYUSB_INCLUDED) || defined(THID_PICO_BT_DEVICE_INCLUDED)
#error "On RP2040 a Bluetooth/BLE input cannot be in the same file as a USB class (TinyUSB) or a Bluetooth/BLE output: put it in its own .cpp file (see examples/bt-to-usb); a Bluetooth input and output cannot be used together"
#endif
#define THID_PICO_BT_HOST_INCLUDED 1
#include "ports/rp2040/PicoBLEHIDInput.h"
namespace thid {
/// BLE HID host: PicoBLEHIDInput.
using BLEHIDInput = PicoBLEHIDInput;
}  // namespace thid
#elif defined(PICO_CYW43_SUPPORTED)
namespace thid {
THID_UNSUPPORTED_INPUT(BLEHIDInput, "select the board setting \"IP/Bluetooth Stack: IPv4 + Bluetooth\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_INPUT(BLEHIDInput, "needs a board with Bluetooth (Pico W, Pico 2 W)");
}  // namespace thid
#endif

#elif THID_PLATFORM_LINUX
namespace thid {
THID_UNSUPPORTED_INPUT(BLEHIDInput, "not available on Linux: pair the device with BlueZ and use LinuxMatchInput");
}  // namespace thid

#else
namespace thid {
THID_UNSUPPORTED_INPUT(BLEHIDInput, "BLE is not supported on this platform");
}  // namespace thid
#endif
