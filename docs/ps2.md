# PS/2 Keyboards and Mice

`PS2KeyboardInput` and `PS2MouseInput` read a PS/2 keyboard or mouse connected to two GPIOs. Their events work with every output: a PS/2 keyboard becomes a BLE keyboard (`NimBLEHIDOutput`), a USB keyboard (`TinyUSBHIDOutput`, `Esp32USBHIDOutput`), or is forwarded over a `Stream`.

```cpp
#include "TinyHID.h"
#include "TinyHID/ports/esp32/NimBLEHIDOutput.h"

PS2KeyboardInput keyboard(4, 5);  // clock GPIO, data GPIO
PS2MouseInput mouse(6, 7);
NimBLEHIDOutput bleOut("TinyHID PS/2");
HIDBridge bridge;

void setup() {
  bridge.addInput(keyboard);
  bridge.addInput(mouse);
  bridge.addOutput(bleOut);
  bridge.begin();
}

void loop() { bridge.loop(); }
```

Examples: [ps2-to-ble](../examples/ps2-to-ble) (ESP32), [ps2-to-usb](../examples/ps2-to-usb) (Raspberry Pi Pico as PS/2 to USB adapter).

Only the host side is supported: the board reads PS/2 devices, but it cannot act as a PS/2 keyboard or mouse towards a PC.

## Wiring

Each device needs its own clock and data pin. The clock pin must support interrupts (all GPIOs on the ESP32 and RP2040 do).

The 6 pin mini-DIN socket, seen from the front of the socket:

| Pin | Signal |
|---|---|
| 1 | Data |
| 3 | GND |
| 4 | +5 V |
| 5 | Clock |
| 2, 6 | not connected |

Both lines are open collector: device and board only pull them low, and pull-up resistors keep them high.

- __5 V devices, 3.3 V boards:__ PS/2 devices need a 5 V supply, and many have their own pull-ups to 5 V. The ESP32 and RP2040 GPIOs are not 5 V tolerant, so put a bidirectional level shifter between the board and both lines, e.g. a BSS138 module. These modules have 10k pull-ups on both sides.
- __Pull-ups:__ the port also enables the internal pull-ups, but they are weak. Without a level shifter module use 4.7k to 10k resistors to the I/O voltage.
- __Power:__ a keyboard needs up to about 100 mA, some with backlight more. Take the 5 V from USB (VBUS) or another 5 V supply.
- PS/2 is not designed for hot plugging. It usually works, but connect the devices while the power is off if you can.

## Keyboard

`PS2KeyboardInput` resets the keyboard at start and decodes scan code set 2, the default of all PS/2 keyboards:

- __Keys:__ all keys of a 104/105 key keyboard, including the extended keys (cursor block, keypad Enter and /, right Ctrl/Alt, GUI and menu keys), Print Screen, Pause/Break, and the Japanese and Korean keys.
- __Events:__ `Keyboard` events carry the full state (modifiers and up to 6 keys), like USB keyboards. Typematic repeat (the keyboard repeating a held key) gives no new events; the receiving host repeats keys itself. A 7th key held at the same time is ignored.
- __Multimedia keys:__ volume, mute, play/pause, next/previous track, stop, mail, calculator, browser keys, power and sleep become `Consumer` events.
- __LEDs:__ Caps Lock, Num Lock and Scroll Lock switch the keyboard LEDs. `setLocalLeds(false)` turns that off, and `setLeds(ps2::LedCaps | ps2::LedNum)` sets them directly. The LED state of the host (e.g. the PC the BLE output is connected to) is not sent back to the keyboard.

## Mouse

`PS2MouseInput` resets the mouse and checks which extensions it supports:

| Device id | Mouse | Packet |
|---|---|---|
| 0 | standard | 3 bytes: 3 buttons, X, Y |
| 3 | IntelliMouse | 4 bytes: adds the wheel |
| 4 | IntelliMouse Explorer | 4 bytes: wheel and buttons 4 and 5 (back, forward) |

`deviceId()` returns the detected id. `setExtensions(false)` keeps the mouse in standard mode. `setSampleRate()` sets the reports per second (default 100), call it before `begin()`. The horizontal wheel of some mice is not supported.

Movement is reported as relative `Mouse` events, already converted to HID directions (Y positive is down, wheel positive is up).

## Connecting and disconnecting

PS/2 cannot signal that a device was plugged in or removed. The inputs handle it like this:

- __Connect:__ a device counts as connected once it answers the reset. While none answers, a new attempt is made every `THID_PS2_RETRY_MS` (2 s). The input then emits `DeviceAdded` with `Transport::PS2`.
- __Plugged in again:__ a device sends its self test result (0xAA) at power up. The input then initializes it again (LEDs, mouse extensions).
- __Removed:__ after `THID_PS2_PING_MS` (2 s) without data, the input sends a command that changes nothing (echo for keyboards, set scaling 1:1 for mice). If the device does not answer, the input emits `DeviceRemoved`, which releases its keys and buttons. `setPingInterval(0)` turns the check off.

## Using your own link

The inputs use a `PS2Link` for the byte transfer. With pin numbers, they create a `PS2Port` on these GPIOs. To use a different transfer, implement `PS2Link` (`begin()`, `read()`, `write()`, `clear()`) and pass it to the constructor:

```cpp
MyPS2Link link;
PS2KeyboardInput keyboard(link);
```

The unit tests ([tests/test_ps2.cpp](../tests/test_ps2.cpp)) do this with a simulated keyboard and mouse. `PS2KeyboardDecoder` and `PS2MouseDecoder` ([PS2Protocol.h](../src/TinyHID/ps2/PS2Protocol.h)) can also be used on their own to decode scan codes and mouse packets.

## How PS2Port works

- __Receiving:__ the device generates the clock (10 to 16.7 kHz) and sends 11 bits per byte: start bit, 8 data bits (LSB first), odd parity and stop bit. `PS2Port` reads the data line in the falling edge interrupt of the clock and puts complete bytes into a buffer (`THID_PS2_RX_BUFFER`, 32 bytes). Bytes with parity or framing errors are dropped and counted in `errors()`. A gap of more than 0.5 ms within a byte resynchronizes the receiver.
- __Sending:__ to send a command, the port pulls the clock low for 120 µs, then pulls data low and releases the clock. The device then clocks the bits in, and the port sets each bit in the interrupt. `write()` waits for the device's acknowledge bit, at most 20 ms. This is also how a missing device is noticed: it does not clock.
- __Commands__ are sent from `loop()`, never from the interrupt. A command waits for the 0xFA acknowledge byte (at most 25 ms), and is sent again up to 2 times if the device answers 0xFE (resend).
- Up to `THID_PS2_MAX_PORTS` (4, at most 8) ports can be used at the same time.

## Settings

| Define | Default | Meaning |
|---|---|---|
| `THID_PS2_MAX_PORTS` | 4 | PS/2 ports that can be active at the same time |
| `THID_PS2_RX_BUFFER` | 32 | received bytes buffered between interrupt and `loop()` |
| `THID_PS2_RETRY_MS` | 2000 | interval of connect attempts while no device answers |
| `THID_PS2_PING_MS` | 2000 | idle time before checking that the device still answers (0: never) |

## Status

The decoders and the keyboard and mouse initialization are unit tested on Linux with simulated devices, and the examples compile for ESP32, ESP32-C3 and Raspberry Pi Pico. `PS2Port` has not been tested with real PS/2 devices yet.
