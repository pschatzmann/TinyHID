// Bluetooth Classic (or BLE) keyboard / mouse / gamepad -> Pico W / Pico 2 W -> USB HID device.
//
// Board: Raspberry Pi Pico W, "USB Stack: Adafruit TinyUSB", "IP/Bluetooth Stack: IPv4 + Bluetooth".
// Put the Bluetooth device into pairing mode; the Pico scans every few seconds until connected.
//
// BTstack and TinyUSB both define hid_report_type_t, so the Bluetooth input lives in its own
// file (bluetooth.cpp) and is only used here through the HIDInput interface.

#include "TinyHID.h"
#include "TinyHID/ports/rp2040/TinyUSBHIDOutput.h"

HIDInput& bluetoothInput();  // bluetooth.cpp

TinyUSBHIDOutput usbOut(PartAll);
HIDBridge bridge;

void setup() {
  Serial1.begin(115200);  // logging on GP0
  THID_LOGGER.begin(Serial1);
  bridge.addInput(bluetoothInput());
  bridge.addOutput(usbOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
