// BLE keyboard / mouse -> ESP32 -> TinyHID frames on a UART -> second board (see serial-to-usb).
//
// Wiring: GPIO 17 (TX) -> RX of the other board, GPIO 16 (RX) <- TX, common GND.
// Libraries: NimBLE-Arduino 2.x

#include "TinyHID.h"
#include "TinyHID/ports/esp32/NimBLEHIDInput.h"

NimBLEHIDInput bleIn;
StreamOutput toUart(Serial1);
HIDBridge bridge;

void setup() {
  Serial.begin(115200);
  THID_LOGGER.begin(Serial);
  Serial1.begin(921600, SERIAL_8N1, 16, 17);
  bridge.addInput(bleIn);
  bridge.addOutput(toUart);
  bridge.begin();
}

void loop() { bridge.loop(); }
