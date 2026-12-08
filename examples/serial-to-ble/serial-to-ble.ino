// TinyHID frames from the USB serial port (e.g. thid-bridge on a PC) -> BLE keyboard/mouse.
//
// Makes a PC's keyboards and mice (also Bluetooth ones) available as a BLE HID device:
//   thid-bridge --in "evdev:My Keyboard:grab" --out serial:/dev/ttyUSB0:921600
//
// Any ESP32 with BLE (ESP32, S3, C3, C6, H2). Libraries: NimBLE-Arduino 2.x
// The serial port carries the frames, so there is no logging on it.

#include "TinyHID.h"
#include "TinyHID/ports/esp32/NimBLEHIDOutput.h"

StreamInput fromPC(Serial);
NimBLEHIDOutput bleOut("TinyHID", PartAll);
HIDBridge bridge;

void setup() {
  Serial.begin(921600);
  bridge.addInput(fromPC);
  bridge.addOutput(bleOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
