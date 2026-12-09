// TinyHID frames from a UART (e.g. from ble-to-serial or thid-bridge on a PC) -> USB HID device.
//
// ESP32-S2/S3: "USB Mode: USB-OTG (TinyUSB)", UART on GPIO 16 (RX) / 17 (TX).
// RP2040/RP2350: "USB Stack: Adafruit TinyUSB", UART Serial1 on GP0 (TX) / GP1 (RX).
// Baud rate 921600 on both sides.

#include "TinyHID.h"
#include "TinyHID/USBHIDOutput.h"

USBHIDOutput usbOut("TinyHID", PartAll);

StreamInput fromUart(Serial1);
HIDBridge bridge;

void setup() {
#if defined(ARDUINO_ARCH_ESP32)
  Serial1.begin(921600, SERIAL_8N1, 16, 17);
#else
  Serial1.begin(921600);
#endif
  bridge.addInput(fromUart);
  bridge.addOutput(usbOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
