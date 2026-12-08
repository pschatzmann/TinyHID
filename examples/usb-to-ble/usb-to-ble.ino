// USB keyboard / mouse / gamepad -> ESP32-S3 (USB host) -> BLE HID device (phone, tablet, PC).
//
// Board: ESP32S3 Dev Module, "USB Mode: USB-OTG (TinyUSB)". The OTG port becomes a USB host:
// connect the keyboard with an OTG adapter and provide 5 V on VBUS (e.g. ESP32-S3-USB-OTG board).
// Libraries: NimBLE-Arduino 2.x. Log output on Serial0 (UART).

#include "TinyHID.h"
#include "TinyHID/ports/esp32/Esp32USBHIDInput.h"
#include "TinyHID/ports/esp32/NimBLEHIDOutput.h"

Esp32USBHIDInput usbIn;
NimBLEHIDOutput bleOut("TinyHID", PartAll);
HIDBridge bridge;

void setup() {
  Serial0.begin(115200);
  THID_LOGGER.begin(Serial0);
  bridge.addInput(usbIn);
  bridge.addOutput(bleOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
