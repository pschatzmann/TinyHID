# BLE Input on the ESP32 (NimBLEHIDInput)

`NimBLEHIDInput` (`BLEHIDInput` of `TinyHID/BLEHIDInput.h` on the ESP32) makes the ESP32 a BLE host (like a phone or PC) for BLE keyboards, mice, media remotes, barcode scanners and gamepads:

```cpp
#include "TinyHID.h"
#include "TinyHID/BLEHIDInput.h"

BLEHIDInput bleIn;                     // connects to any BLE HID device
PrintOutput printer(Serial);
HIDBridge bridge;

void setup() {
  Serial.begin(115200);
  // bleIn.setNameFilter("K380");      // optional: only devices whose name contains "K380"
  bridge.addInput(bleIn);
  bridge.addOutput(printer);           // or a USB, BLE, CH9350, Stream or callback output
  bridge.begin();
}

void loop() { bridge.loop(); }
```

- __Finding devices:__ it scans while a slot is free and takes devices that advertise the HID service or a HID appearance, and devices that are already bonded (they often reconnect without advertising their services). Put a new device into pairing mode; with several devices around use `setNameFilter()`.
- __Pairing:__ "Just Works" with bonding (no PIN). Bonds are kept in flash, so devices reconnect after a restart without pairing mode. `NimBLEDevice::deleteAllBonds()` forgets them. Devices that need a PIN or passkey cannot pair.
- __Several devices:__ up to `THID_BLE_MAX_DEVICES` (3) at the same time, limited also by NimBLE's connections (3 by default, shared with a `NimBLEHIDOutput` in the same sketch). `HIDEvent::device` is the slot (0, 1, 2).
- __Events:__ `DeviceAdded` with the name, then Keyboard, Mouse, Consumer and Gamepad events decoded from the device's own report map; `DeviceRemoved` on disconnect, so no key stays pressed. `setRawEvents(true)` also emits the report map and the original reports.
- __Not supported:__ vendor/product id (reported as 0000:0000), keyboard LEDs towards the device, Bluetooth Classic devices (see [Arduino ESP32](platforms.md#arduino-esp32)).
- __Tested__ with a Linux PC as BLE keyboard/mouse (`thid-bridge --out ble`).

Examples: [ble-to-usb](../examples/ble-to-usb), [ble-to-serial](../examples/ble-to-serial), [ble-to-tcp](../examples/ble-to-tcp), [ble-to-ch9350](../examples/ble-to-ch9350).
