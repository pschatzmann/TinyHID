// USB barcode scanner on a CH9350 module -> text lines on the serial monitor.
// No USB host support needed on the board: any ESP32 or RP2040 with a free UART.
//
// Wiring: module TX -> board RX (Serial1), module RX -> board TX, GND, 5 V. 115200 baud.

#include "TinyHID.h"

CH9350Input ch9350(Serial1);
KeyboardTextSink text;
HIDBridge bridge;

void onLine(const char* line, uint16_t device, void*) {
  Serial.print("scanned: ");
  Serial.println(line);
}

void setup() {
  Serial.begin(115200);
#if defined(ARDUINO_ARCH_ESP32)
  Serial1.begin(115200, SERIAL_8N1, 16, 17);
#else
  Serial1.begin(115200);
#endif
  text.setCallback(onLine);
  bridge.addInput(ch9350);
  bridge.addOutput(text);
  bridge.begin();
}

void loop() { bridge.loop(); }
