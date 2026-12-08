// Bluetooth input in a separate translation unit (see bt-to-usb.ino).
#include "TinyHID.h"
#include "TinyHID/ports/rp2040/PicoBTHIDInput.h"

static PicoBTHIDInput btIn(false);  // true = BLE

HIDInput& bluetoothInput() { return btIn; }
