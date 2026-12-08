// TinyHID frames over TCP (WiFi) -> USB HID device.
// Sender: ble-to-tcp, or a PC: thid-bridge --in evdev:/dev/input/event3:grab --out tcp:<board ip>:7000
//
// ESP32-S2/S3: "USB Mode: USB-OTG (TinyUSB)".
// Pico W / Pico 2 W: "USB Stack: Adafruit TinyUSB".

#include <WiFi.h>

#include "TinyHID.h"
#if defined(ARDUINO_ARCH_ESP32)
#include "TinyHID/ports/esp32/Esp32USBHIDOutput.h"
Esp32USBHIDOutput usbOut(PartAll);
#else
#include "TinyHID/ports/rp2040/TinyUSBHIDOutput.h"
TinyUSBHIDOutput usbOut(PartAll);
#endif

const char* SSID = "ssid";
const char* PASSWORD = "password";

WiFiServer server(7000);
WiFiClient client;
StreamInput fromTcp(client);
HIDBridge bridge;

void setup() {
  WiFi.begin(SSID, PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(200);
  server.begin();
  bridge.addInput(fromTcp);
  bridge.addOutput(usbOut);
  bridge.begin();
}

void loop() {
  WiFiClient next = server.accept();
  if (next) {
    client = next;  // a new sender replaces the old one
    client.setNoDelay(true);
  }
  bridge.loop();
}
