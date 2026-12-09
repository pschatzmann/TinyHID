// Bluetooth input in a separate translation unit (see bt-to-usb.ino).
#include "TinyHID.h"
#include "TinyHID/Bluetooth.h"

static BTHIDInput btIn;  // Bluetooth Classic; BLE: TinyHID/BLE.h, BLEHIDInput

HIDInput& bluetoothInput() { return btIn; }
