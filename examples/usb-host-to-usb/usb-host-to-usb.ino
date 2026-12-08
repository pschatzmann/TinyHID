// USB keyboard / mouse on a second USB port (Pico-PIO-USB on GP16/GP17) -> RP2040 -> USB HID device
// on the native port: a USB "filter" between keyboard and PC (remapping, logging, macros ...).
//
// Board: Raspberry Pi Pico / Pico 2, "USB Stack: Adafruit TinyUSB", CPU speed 120 or 240 MHz.
// Libraries: Pico-PIO-USB. Wiring: GP16 = D+, GP17 = D-, 5 V and GND to the USB socket.

#include "TinyHID.h"
#include "TinyHID/ports/rp2040/TinyUSBHIDInput.h"
#include "TinyHID/ports/rp2040/TinyUSBHIDOutput.h"

TinyUSBHIDInput usbIn;
TinyUSBHIDOutput usbOut(PartAll);
HIDBridge bridge;

// core 0: bridge and USB device
void setup() {
  usbIn.setSecondCore(true);
  bridge.addInput(usbIn);
  bridge.addOutput(usbOut);
  bridge.begin();
}

void loop() { bridge.loop(); }

// core 1: USB host (PIO USB needs exact timing)
void setup1() {
  usbIn.setPioPins(16);
  usbIn.beginHost();
}

void loop1() { usbIn.task(); }
