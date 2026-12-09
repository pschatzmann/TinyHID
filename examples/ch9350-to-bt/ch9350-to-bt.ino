// USB keyboard / mouse via a CH9350 module -> Pico W / Pico 2 W -> Bluetooth HID device.
//
// Board: Raspberry Pi Pico W, "IP/Bluetooth Stack: IPv4 + Bluetooth".
// Wiring: module TX -> GP1 (Serial1 RX), module RX -> GP0 (Serial1 TX), GND, 5 V.

#include "TinyHID.h"
#include "TinyHID/Bluetooth.h"

CH9350Input ch9350(Serial1);
BTHIDOutput btOut("TinyHID");  // Bluetooth Classic; BLE: TinyHID/BLE.h, BLEHIDOutput
HIDBridge bridge;

void setup() {
  Serial.begin(115200);
  THID_LOGGER.begin(Serial);
  Serial1.begin(115200);
  bridge.addInput(ch9350);
  bridge.addOutput(btOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
