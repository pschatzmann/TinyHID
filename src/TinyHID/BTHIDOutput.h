#pragma once
/**
 * @file BTHIDOutput.h
 * @brief BTHIDOutput: Bluetooth Classic HID device, with the implementation for the current board.
 *
 * | Platform | Implementation |
 * |---|---|
 * | ESP32 (ESP-IDF build, see examples/idf-classic-bt) | IdfBTHIDOutput |
 * | Pico W / Pico 2 W | PicoBTHIDOutput |
 * | Linux | – |
 *
 * Constructor: `BTHIDOutput(name, parts)`. Where it is not available, creating a BTHIDOutput stops the compilation
 * with an explanation; including this header alone is fine.
 */
#include "../TinyHID.h"
#include "core/Unsupported.h"

#if THID_PLATFORM_ESP32
#include "sdkconfig.h"
#if defined(CONFIG_BT_HID_DEVICE_ENABLED)
#include "ports/esp32/IdfBTHIDOutput.h"
namespace thid {
/// Bluetooth Classic HID device: IdfBTHIDOutput.
using BTHIDOutput = IdfBTHIDOutput;
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(BTHIDOutput, "needs the original ESP32 and an ESP-IDF build with CONFIG_BT_HID_DEVICE_ENABLED (see examples/idf-classic-bt)");
}  // namespace thid
#endif

#elif THID_PLATFORM_RP2040
#if defined(PICO_CYW43_SUPPORTED) && defined(ENABLE_CLASSIC)
#if defined(THID_TINYUSB_INCLUDED) || defined(THID_PICO_BT_HOST_INCLUDED)
#error "On RP2040 a Bluetooth/BLE output cannot be in the same file as a USB class (TinyUSB) or a Bluetooth/BLE input: put it in its own .cpp file (see examples/bt-to-usb); a Bluetooth input and output cannot be used together"
#endif
#define THID_PICO_BT_DEVICE_INCLUDED 1
#include "ports/rp2040/PicoBTHIDOutput.h"
namespace thid {
/// Bluetooth Classic HID device: PicoBTHIDOutput.
using BTHIDOutput = PicoBTHIDOutput;
}  // namespace thid
#elif defined(PICO_CYW43_SUPPORTED)
namespace thid {
THID_UNSUPPORTED_OUTPUT(BTHIDOutput, "select the board setting \"IP/Bluetooth Stack: IPv4 + Bluetooth\"");
}  // namespace thid
#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(BTHIDOutput, "needs a board with Bluetooth (Pico W, Pico 2 W)");
}  // namespace thid
#endif

#elif THID_PLATFORM_LINUX
namespace thid {
THID_UNSUPPORTED_OUTPUT(BTHIDOutput, "Bluetooth Classic HID output is not supported on Linux");
}  // namespace thid

#else
namespace thid {
THID_UNSUPPORTED_OUTPUT(BTHIDOutput, "Bluetooth Classic is not supported on this platform");
}  // namespace thid
#endif
