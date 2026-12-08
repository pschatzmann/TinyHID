// BLE keyboard / mouse -> ESP32 -> CH9350 module in upper computer mode -> USB on the PC.
// Gives a USB keyboard to boards without native USB (ESP32, ESP32-C3).
//
// Module: SEL low (upper computer), S0 low = working state 2 (relative mouse).
// Wiring: GPIO 17 (TX) -> module RX, module TX -> GPIO 16 (RX), GND, 5 V. 115200 baud.
// Libraries: NimBLE-Arduino 2.x

#include "TinyHID.h"
#include "TinyHID/ports/esp32/NimBLEHIDInput.h"

NimBLEHIDInput bleIn;
CH9350Output ch9350(Serial1);
HIDBridge bridge;

void setup() {
  Serial.begin(115200);
  THID_LOGGER.begin(Serial);
  Serial1.begin(115200, SERIAL_8N1, 16, 17);
  bridge.addInput(bleIn);
  bridge.addOutput(ch9350);
  bridge.begin();
}

void loop() { bridge.loop(); }
