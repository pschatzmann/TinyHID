// BLE keyboard / mouse / remote -> ESP32-S3 (or S2/P4) -> USB HID device on the PC.
//
// Board: ESP32S3 Dev Module, "USB Mode: USB-OTG (TinyUSB)", connect the OTG ("USB") port to the PC.
// Libraries: NimBLE-Arduino 2.x
// Put the BLE device into pairing mode; log output goes to Serial0 (UART, 115200).

#include "TinyHID.h"
#include "TinyHID/ports/esp32/NimBLEHIDInput.h"
#include "TinyHID/ports/esp32/Esp32USBHIDOutput.h"

NimBLEHIDInput bleIn;
Esp32USBHIDOutput usbOut(PartKeyboardMouse);
HIDBridge bridge;

void setup() {
  Serial0.begin(115200);
  THID_LOGGER.begin(Serial0, Logger::LogLevel::Info);
  usbOut.setProductName("TinyHID");
  bridge.addInput(bleIn);
  bridge.addOutput(usbOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
