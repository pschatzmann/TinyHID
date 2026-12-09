# Potential Improvements

Ideas for extending TinyHID. None of this is implemented yet unless noted otherwise.

## Additional microcontrollers

Adding a platform needs a `THID_PLATFORM_*` macro, the port classes under `src/TinyHID/ports/<platform>/`, and one branch in each common header (`BLEHIDOutput.h`, `USBHIDOutput.h` ...). Sketches don't change. `PS2*Input`, `CH9350*`, `Stream*` and the bridge are platform independent. Only `PS2Port` uses GPIOs and interrupts, through the Arduino API.

### Good fits

| Microcontroller | Boards | What it would add | Possible base |
|---|---|---|---|
| nRF52840 | Adafruit Feather nRF52840, Seeed XIAO nRF52840, nice!nano, Arduino Nano 33 BLE | BLE and native USB on one low power chip, which no ESP32 has: `BLEHIDInput` → `USBHIDOutput` on one board. Popular for DIY keyboards. | Adafruit nRF52 core: Bluefruit (BLE HID device, `BLEClientHidAdafruit` as HID host) and TinyUSB (`TinyUSBHIDOutput`) |
| Teensy 4.0 / 4.1 | PJRC Teensy | The best USB host support on Arduino (USBHost_t36: keyboards, mice, joysticks, hubs, Bluetooth via dongle). The Teensy 4.1 has a separate host port, so it is ideal for a USB filter (remapping, macros). | USBHost_t36, Teensy USB device |

### Reasonable, with less gain

| Microcontroller | Boards | What it would add |
|---|---|---|
| SAMD21 / SAMD51 | Arduino Zero, MKR, Adafruit M0/M4, Seeed XIAO SAMD21 | USB device via TinyUSB, no Bluetooth. A cheap USB output for `StreamInput`, `CH9350Input` or `PS2*Input`. |
| STM32 | STM32duino, e.g. "Black Pill" F401/F411 | Cheap and common. USB device HID is available. USB host on the OTG port has weak Arduino support. |
| Renesas RA4M1 | Arduino Uno R4 Minima / WiFi | USB device HID (the core's TinyUSB) on a widespread official board. On the R4 WiFi the Bluetooth radio is on the ESP32-S3 coprocessor and not usable for HID. |

### Probably not worth it

- __ATmega32U4__ (Leonardo, Pro Micro): USB device only, and 2.5 KB of RAM is tight for the bridge, the state merging and the descriptors.
- __CH32V203 / CH32V307__ (WCH, the maker of the CH9350): USB host and device on very cheap chips, but the Arduino core is still immature. Worth watching.

### Probably free

__ESP32-C5 / ESP32-C61__ are ESP32 variants with BLE, so NimBLE and the `#if` logic of the common headers should already cover them. This still needs a compile check.

## Arduino Nano 33 BLE / BLE Sense (nRF52840, Mbed core)

The Nano 33 BLE boards were checked with the Arduino Mbed OS core (`arduino:mbed_nano:nano33ble`, 4.6.0). The results were compile only; nothing ran on hardware.

- __Platform independent part compiles:__ `PS2KeyboardInput`, `CH9350Input`, `StreamInput`, `CallbackOutput` and `HIDBridge` build (95 KB flash, 47 KB RAM for a sketch with all of them). This needed one change, which is done: `Lock` uses `noInterrupts()`/`interrupts()` on Arduino boards other than ESP32 and RP2040 (enough for single-core chips), because the Mbed toolchain has no `std::mutex`.
- __Common headers:__ they compile, and creating a `USBHIDOutput` or `BLEHIDOutput` stops with "not supported on this platform".

This board runs the Mbed core, not the Adafruit nRF52 core, so Bluefruit and TinyUSB are not available. Options, in the suggested order:

1. __USB output (`MbedUSBHIDOutput`):__ Mbed's `USBHID` class accepts a custom report descriptor, so a port based on `ReportOutput` should be simple. The Nano would then be a USB keyboard or mouse fed by PS/2, a CH9350, or an ESP32 with `BLEHIDInput` over a UART (`StreamOutput` → `StreamInput`).
2. __BLE output:__ possible with ArduinoBLE as an HID-over-GATT peripheral. The risk: Windows, macOS, Android and iOS require an encrypted, bonded connection for HID. It is not clear whether ArduinoBLE's pairing support on this board is good enough, so this must be tested with real hosts.
3. __BLE input:__ ArduinoBLE can act as a central and subscribe to HID reports, but most keyboards also require bonding (same risk).
4. __Alternative:__ flash the Adafruit nRF52 bootloader (needs an SWD programmer) and use the Adafruit core. Bluefruit and TinyUSB then work, and `TinyUSBHIDOutput` can mostly be reused. The board no longer runs the official core.
