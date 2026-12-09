// Bluetooth input in a separate translation unit (see bt-to-usb.ino).
#include "TinyHID.h"
#include "TinyHID/BTHIDInput.h"

static BTHIDInput btIn;  // Bluetooth Classic; BLE: TinyHID/BLEHIDInput.h

HIDInput& bluetoothInput() { return btIn; }
