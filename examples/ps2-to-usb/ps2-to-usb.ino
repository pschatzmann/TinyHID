// PS/2 keyboard and mouse -> Raspberry Pi Pico -> USB HID device: an active PS/2 to USB adapter.
//
// Board: Raspberry Pi Pico / Pico 2, "USB Stack: Adafruit TinyUSB".
// Wiring: PS/2 devices need 5 V (VBUS pin). Connect clock and data through a bidirectional
// level shifter (e.g. BSS138 module, 3.3 V <-> 5 V, it has the pull-up resistors):
//   keyboard: clock GP2, data GP3    mouse: clock GP4, data GP5
// Leave out the input you do not need.

#include "TinyHID.h"
#include "TinyHID/ports/rp2040/TinyUSBHIDOutput.h"

PS2KeyboardInput keyboard(2, 3);  // clock, data
PS2MouseInput mouse(4, 5);
TinyUSBHIDOutput usbOut;  // keyboard, mouse and consumer control
HIDBridge bridge;

void setup() {
  bridge.addInput(keyboard);
  bridge.addInput(mouse);
  bridge.addOutput(usbOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
