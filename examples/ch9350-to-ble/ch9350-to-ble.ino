// USB keyboard / mouse on a CH9350 module (lower computer mode) -> ESP32 -> BLE HID device.
// Works on every ESP32 with BLE, also without native USB (ESP32, ESP32-C3, C6).
//
// Wiring: module TX -> GPIO 16 (RX), module RX -> GPIO 17 (TX), GND, 5 V. 115200 baud.
// Libraries: NimBLE-Arduino 2.x

#include "TinyHID.h"
#include "TinyHID/ports/esp32/NimBLEHIDOutput.h"

const int RX_PIN = 16, TX_PIN = 17;

CH9350Input ch9350(Serial1);
NimBLEHIDOutput bleOut("TinyHID");
HIDBridge bridge;

void setup() {
  Serial.begin(115200);
  THID_LOGGER.begin(Serial);
  Serial1.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN);
  bridge.addInput(ch9350);
  bridge.addOutput(bleOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
