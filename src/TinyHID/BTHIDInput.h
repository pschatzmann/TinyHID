#pragma once
/**
 * @file BTHIDInput.h
 * @brief BTHIDInput: Bluetooth Classic HID host, with the implementation for the current board.
 *
 * | Platform | Implementation |
 * |---|---|
 * | ESP32 (ESP-IDF build, see examples/idf-classic-bt) | IdfBTHIDInput |
 * | Pico W / Pico 2 W | PicoBTHIDInput |
 * | Linux | – (pair the device with BlueZ, use LinuxMatchInput) |
 *
 * Constructor: `BTHIDInput(name)`. Where it is not available, creating a BTHIDInput stops the compilation
 * with an explanation; including this header alone is fine.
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
THID_UNSUPPORTED_INPUT(BTHIDInput, "needs the original ESP32 and an ESP-IDF build with CONFIG_BT_HID_HOST_ENABLED (see examples/idf-classic-bt)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(PICO_CYW43_SUPPORTED) && defined(ENABLE_CLASSIC)
#if defined(THID_TINYUSB_INCLUDED) || defined(THID_PICO_BT_DEVICE_INCLUDED)
#error "On RP2040 a Bluetooth/BLE input cannot be in the same file as a USB class (TinyUSB) or a Bluetooth/BLE output: put it in its own .cpp file (see examples/bt-to-usb); a Bluetooth input and output cannot be used together"
#endif
#define THID_PICO_BT_HOST_INCLUDED 1
#include "ports/rp2040/PicoBTHIDInput.h"
namespace thid {
/// Bluetooth Classic HID host: PicoBTHIDInput.
using BTHIDInput = PicoBTHIDInput;
}  // namespace thid
#elif defined(PICO_CYW43_SUPPORTED)
namespace thid {
THID_UNSUPPORTED_INPUT(BTHIDInput, "select the board setting \"IP/Bluetooth Stack: IPv4 + Bluetooth\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_INPUT(BTHIDInput, "needs a board with Bluetooth (Pico W, Pico 2 W)");
}  // namespace thid
#endif

#elif THID_PLATFORM_LINUX
namespace thid {
THID_UNSUPPORTED_INPUT(BTHIDInput, "not available on Linux: pair the device with BlueZ and use LinuxMatchInput");
}  // namespace thid

#else
namespace thid {
THID_UNSUPPORTED_INPUT(BTHIDInput, "Bluetooth Classic is not supported on this platform");
}  // namespace thid
#endif
