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

Status with the Arduino Mbed OS core (`arduino:mbed_nano:nano33ble`, 4.6.0), tested on a Nano 33 BLE Sense:

- __Done: platform support.__ `THID_PLATFORM_MBED` is set for all Arduino Mbed OS cores. `Lock` uses `noInterrupts()`/`interrupts()` there (and on other Arduino boards except the ESP32 and the RP2040), because the Mbed toolchain has no `std::mutex`. The bridge and `PrintOutput` run on the board. `PS2*Input`, `CH9350*` and `Stream*` compile but have not been tested on it.
- __Done: USB output.__ `MbedUSBHIDOutput` (`USBHIDOutput` on Mbed) uses the core's `USBHID` library with the TinyHID report descriptor. Tested with a Linux host: the device enumerates as keyboard, mouse and gamepad next to the USB serial port, the descriptor arrives unchanged, and reports are accepted at 1 ms polling. The USB product name is the board name set by the core. The core enumerates before `setup()`, so create the object globally and select the parts in the constructor (if `begin()` sees changed parts, it enumerates again).
- __Done: BLE output.__ `ArduinoBLEHIDOutput` (`BLEHIDOutput` on Mbed) is a HID-over-GATT peripheral with the ArduinoBLE library: HID, battery and device information services; the HID characteristics require encryption, so the host pairs on the first connection. Tested with Linux (BlueZ): LE Secure Connections pairing with bonding, keyboard and mouse input devices with the TinyHID descriptor, reports sent, and reconnecting with the stored key. ArduinoBLE only hands over the key when the host sends an identity address, which BlueZ with a public address does not, so the class stores the key of the encrypted link itself.
- __Done: keep the pairing keys.__ The keys are stored in the internal flash with the Mbed KVStore (`MbedKVBondStorage`). Tested: after a reset the host reconnects without pairing again. Other ArduinoBLE boards can provide a `BLEBondStorage` with `setBondStorage()`.
- __Open: other BLE hosts.__ Windows, macOS, Android and iOS have not been tested. These hosts use resolvable private addresses and send an identity address, so they use ArduinoBLE's normal key path.
- __Open: BLE input.__ ArduinoBLE (2.1.1) cannot pair as a central: it only answers pairing requests (peripheral role), the handler for the pairing response is empty, security requests are ignored, and it cannot start encryption with a stored key. Nearly all BLE keyboards, mice and remotes require an encrypted link before they send reports, so an ArduinoBLE input would only work with devices that allow unencrypted access. Options:
  - Add central pairing (LE Secure Connections initiator and LE Start Encryption) to ArduinoBLE, ideally as a contribution to the library. Its crypto functions (`btct`) and HCI layer can be reused. Notes from reading the 2.1.1 sources:
    - `L2CAPSignalingClass::handleSecurityData()` (`utility/L2CAPSignaling.cpp`) has the responder flow. The central needs to send the Pairing Request, handle the Pairing Response (its handler is empty), the Security Request (0x0B, not handled), the responder's Pairing Confirm and Random (check Cb with f4), and send its own DHKey Check (Ea).
    - The events `READ_LOCAL_P256_COMPLETE` and `GENERATE_DH_KEY_COMPLETE` (`utility/HCI.cpp`) always act as the responder: they send the public key and the Pairing Confirm. They need to branch on the role of the connection (`ATT.addConnection()` gets it).
    - `smCalculateLTKandConfirm()` computes f5/f6 with the central as A. For the central, the roles of the addresses, nonces and IO capabilities swap.
    - Missing HCI command: LE Enable Encryption (0x2019) with the LTK (EDIV and Rand 0 for Secure Connections), for pairing and for reconnecting with a stored key. `EVT_ENCRYPTION_CHANGE` then marks the link as encrypted, and the key distribution there is written for the responder.
    - Then `ArduinoBLEHIDInput`: scan for 0x1812, connect, pair, read the report map, subscribe to the input reports, and convert them with the descriptor parser like `NimBLEHIDInput`.
    - Test peripheral: `thid-bridge --out ble` on a Linux PC (its HID characteristics require encryption), or a real BLE keyboard.
  - Use the Adafruit nRF52 core, whose Bluefruit library pairs as a central.
  - Use another board as BLE input (e.g. an ESP32 with `BLEHIDInput`) and forward the events over a UART to the Nano (`StreamOutput` → `StreamInput`).
- __Alternative:__ flash the Adafruit nRF52 bootloader (needs an SWD programmer) and use the Adafruit core. Bluefruit and TinyUSB then work, and `TinyUSBHIDOutput` can mostly be reused. The board no longer runs the official core.

With the USB output, the Nano already works as a USB keyboard or mouse fed by PS/2, a CH9350, or an ESP32 with `BLEHIDInput` over a UART (`StreamOutput` → `StreamInput`).

The other Mbed OS cores use the same USB library. `serial-to-usb` also compiles for the Raspberry Pi Pico with the Arduino Mbed RP2040 core, which is detected as `THID_PLATFORM_MBED`, not as `THID_PLATFORM_RP2040`. The Nano RP2040 Connect, Portenta and Giga have not been checked (their cores are not installed here).
