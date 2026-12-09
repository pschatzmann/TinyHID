// PS/2 keyboard and mouse -> ESP32 -> BLE HID device (phone, tablet, PC).
//
// Board: any ESP32 with BLE (ESP32, S3, C3, C6). Libraries: NimBLE-Arduino 2.x.
// Wiring: PS/2 devices need 5 V. Connect clock and data through a bidirectional level
// shifter (e.g. BSS138 module, 3.3 V <-> 5 V, it has the pull-up resistors):
//   keyboard: clock GPIO 4, data GPIO 5    mouse: clock GPIO 6, data GPIO 7
// Leave out the input you do not need.

#include "TinyHID.h"
#include "TinyHID/ports/esp32/NimBLEHIDOutput.h"

PS2KeyboardInput keyboard(4, 5);  // clock, data
PS2MouseInput mouse(6, 7);
NimBLEHIDOutput bleOut("TinyHID PS/2");
HIDBridge bridge;

void setup() {
  Serial.begin(115200);
  THID_LOGGER.begin(Serial, Logger::LogLevel::Info);
  bridge.addInput(keyboard);
  bridge.addInput(mouse);
  bridge.addOutput(bleOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
