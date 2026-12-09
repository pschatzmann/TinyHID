# TinyHID

[![Arduino Library](https://img.shields.io/badge/Arduino-Library-blue.svg)](https://www.arduino.cc/reference/en/libraries/)
[![CMake](https://img.shields.io/badge/CMake-Supported-blue.svg)](https://github.com/pschatzmann/arduino-audio-tools/blob/main/CMakeLists.txt)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](https://opensource.org/licenses/MIT)

A __header-only C++ Arduino library__ that takes keyboards, mice, media remotes, barcode scanners and gamepads from __several input devices at the same time__ and delivers their events to __several outputs__: process them in your own code, turn them into a different kind of device (e.g. a BLE keyboard into a USB keyboard), or forward them to another board or PC.

```
 inputs (any number)                                   outputs (any number)
 BLE / Bluetooth devices ─┐                        ┌─► BLE / Bluetooth HID device
 USB keyboards, mice     ─┤                        ├─► USB HID device
 PS/2 keyboards, mice    ─┤                        │
 CH9350 module           ─┼─► HIDBridge (routing) ─┼─► CH9350 module (USB to a PC)
 Stream (Serial, TCP)    ─┤                        ├─► Stream ──► other board / PC
 Linux evdev / hidraw    ─┘                        └─► your callback, text, log ...
```

- __Many to many:__ every input is routed to every output by default; `route()` limits an input to selected outputs and event types
- __Process:__ handle the events in your own code with `CallbackOutput` (or your own `HIDOutput`), turn barcode scanner input into text lines, or log them
- __Bridge:__ events are normalized (keyboard, mouse, consumer, gamepad), so every input works with every output across __BLE__, __Bluetooth Classic__, __USB__, __PS/2__ (input) and __CH9350 modules__. Keys from several keyboards are merged; disconnecting a device releases its keys. Raw passthrough (report descriptor + reports) is available as well
- __Forward:__ events travel over any Arduino `Stream` (UART, WiFi TCP) between boards, or through a loopback on the same board; framing with COBS and CRC, link loss releases all keys
- Report descriptors of any device are parsed (keyboards incl. NKRO, mice with 8/12/16 bit axes, gamepads with hat switch, consumer controls)
- Runs and is tested on Linux with CMake; the `thid-bridge` command line tool makes a PC a bridge node (also as BLE keyboard/mouse)

Runs on ESP32 (incl. S2/S3/P4/C3/C6/H2), RP2040/RP2350 (incl. Pico W) and Linux: see [Platforms](docs/platforms.md) for which input and output classes each one supports.

## Example

```cpp
#include "TinyHID.h"
#include "TinyHID/BLE.h"       // BLEHIDInput, BLEHIDOutput
#include "TinyHID/USB.h"       // USBHIDInput, USBHIDOutput

BLEHIDInput bleIn;             // BLE keyboard, mouse, remote ...
USBHIDOutput usbOut;           // appears as USB keyboard/mouse on the PC
HIDBridge bridge;

void setup() {
  Serial0.begin(115200);
  THID_LOGGER.begin(Serial0, Logger::LogLevel::Info);  // optional logging
  bridge.addInput(bleIn);
  bridge.addOutput(usbOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
```

`TinyHID/BLE.h`, `TinyHID/USB.h` and `TinyHID/Bluetooth.h` select the implementation for the board, e.g. on an ESP32-S3 `BLEHIDInput` is `NimBLEHIDInput` and `USBHIDOutput` is `Esp32USBHIDOutput`. On a board without the feature, the compiler explains what is missing (see [Platforms](docs/platforms.md#common-headers)).

More in [examples](examples).

## Documentation

- [Platforms and board settings](docs/platforms.md): supported inputs and outputs per platform, Arduino IDE board settings, Arduino ESP32 restrictions
- [BLE input](docs/ble-input.md): using BLE keyboards, mice and remotes with `NimBLEHIDInput`
- [Routing and processing events](docs/events.md): `route()`, `CallbackOutput`, custom inputs and outputs
- [Forwarding over a Stream](docs/stream.md): sending events between boards via Serial or TCP
- [CH9350 modules](docs/ch9350.md): USB input and output via a CH9350 module
- [PS/2 keyboards and mice](docs/ps2.md): wiring, `PS2KeyboardInput`, `PS2MouseInput` and how the PS/2 port works
- [Linux](docs/linux.md): CMake build, tests and the `thid-bridge` command line tool
- [Status](docs/status.md): what has been tested on which hardware
- [Class Documentation](https://pschatzmann.github.io/TinyHID/annotated.html) Generated Doxygen Documentation


## Installation in Arduino

Download the library as zip and call Sketch -> Include Library -> Add .ZIP Library, or clone it into the Arduino libraries folder:

```
cd ~/Documents/Arduino/libraries
git clone https://github.com/pschatzmann/TinyHID.git
```

## License

MIT
