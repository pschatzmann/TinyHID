// BLE keyboard / mouse -> ESP32 -> TinyHID frames over TCP (WiFi) -> tcp-to-usb board
// or a PC running: thid-bridge --in tcp-listen:7000 --out uinput
//
// Libraries: NimBLE-Arduino 2.x

#include <WiFi.h>

#include "TinyHID.h"
#include "TinyHID/ports/esp32/NimBLEHIDInput.h"

const char* SSID = "ssid";
const char* PASSWORD = "password";
const char* HOST = "192.168.1.20";  // receiver
const uint16_t PORT = 7000;

WiFiClient client;
// BLE host: connects to up to 3 BLE keyboards/mice (pairing mode the first time; bonded devices
// reconnect by themselves). bleIn.setNameFilter("...") limits it to devices with this name.
NimBLEHIDInput bleIn;
StreamOutput toTcp(client);
HIDBridge bridge;

void setup() {
  Serial.begin(115200);
  THID_LOGGER.begin(Serial);
  WiFi.begin(SSID, PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(200);
  bridge.addInput(bleIn);
  bridge.addOutput(toTcp);
  bridge.begin();
}

void loop() {
  if (!client.connected()) {
    static uint32_t last = 0;
    if (millis() - last > 2000) {
      last = millis();
      if (client.connect(HOST, PORT)) {
        client.setNoDelay(true);
        toTcp.begin();  // hello frame: the receiver releases old state
      }
    }
  }
  bridge.loop();
}
