# Platforms and Board Settings

## Common headers

Each platform independent class has its own header (`TinyHID/<Class>.h`), which selects the implementation for the board:

| Header | Class | Constructor |
|---|---|---|
| `TinyHID/BLEHIDInput.h` | `BLEHIDInput`: BLE host | `BLEHIDInput(name)` |
| `TinyHID/BLEHIDOutput.h` | `BLEHIDOutput`: BLE HID device | `BLEHIDOutput(name, parts)` |
| `TinyHID/USBHIDInput.h` | `USBHIDInput`: USB host | `USBHIDInput()` |
| `TinyHID/USBHIDOutput.h` | `USBHIDOutput`: USB HID device | `USBHIDOutput(name, parts)` |
| `TinyHID/BTHIDInput.h` | `BTHIDInput`: Bluetooth Classic host | `BTHIDInput(name)` |
| `TinyHID/BTHIDOutput.h` | `BTHIDOutput`: Bluetooth Classic device | `BTHIDOutput(name, parts)` |

`name` is the name the board shows to the host (BLE/Bluetooth name, USB product name; default "TinyHID"), `parts` selects the device types of the report descriptor (default `PartKeyboardMouse`: keyboard, mouse and consumer control).

```cpp
#include "TinyHID.h"
#include "TinyHID/BLEHIDInput.h"
#include "TinyHID/USBHIDOutput.h"

BLEHIDInput bleIn;
USBHIDOutput usbOut("My Keyboard", PartAll);
```

If the board does not support a class, or a board setting is missing, creating an object of it stops the compilation with an explanation, e.g. on an ESP32-C3:

```
static assertion failed: USBHIDOutput: this ESP32 has no USB-OTG port: use a CH9350 module (CH9350Output)
```

Including the header alone does not fail, so a sketch for several boards can include all headers and use what the board has. The platform classes (table below) can still be used directly, e.g. for features only one of them has (`NimBLEHIDInput::setNameFilter()`, `TinyUSBHIDInput::setPioPins()`).

## Supported inputs and outputs

Use the classes of the first column; the platform columns show the class they stand for (– : not available).

| Class | Header | ESP32, C3, C6, H2 | ESP32-S2, S3, P4 | RP2040 / RP2350 | Linux | Nano 33 BLE (Mbed) |
|---|---|---|---|---|---|---|
| `BLEHIDInput` | `TinyHID/BLEHIDInput.h` | `NimBLEHIDInput` | `NimBLEHIDInput` (S3) | `PicoBLEHIDInput` (Pico W) | – (pair with BlueZ, `LinuxMatchInput`) | – |
| `BLEHIDOutput` | `TinyHID/BLEHIDOutput.h` | `NimBLEHIDOutput` | `NimBLEHIDOutput` (S3) | `PicoBLEHIDOutput` (Pico W) | `LinuxBLEHIDOutput` (BlueZ) | `ArduinoBLEHIDOutput` (ArduinoBLE library) |
| `BTHIDInput` (Classic) | `TinyHID/BTHIDInput.h` | `IdfBTHIDInput` (ESP32, ESP-IDF build) | – | `PicoBTHIDInput` (Pico W) | – (pair with BlueZ, `LinuxMatchInput`) | – |
| `BTHIDOutput` (Classic) | `TinyHID/BTHIDOutput.h` | `IdfBTHIDOutput` (ESP32, ESP-IDF build) | – | `PicoBTHIDOutput` (Pico W) | – | – |
| `USBHIDInput` (host) | `TinyHID/USBHIDInput.h` | – (`CH9350Input`) | `Esp32USBHIDInput` | `TinyUSBHIDInput` (native or PIO-USB) | – (`LinuxMatchInput`) | – (`CH9350Input`) |
| `USBHIDOutput` (device) | `TinyHID/USBHIDOutput.h` | – (`CH9350Output`) | `Esp32USBHIDOutput` | `TinyUSBHIDOutput` | `LinuxUHIDOutput` | `MbedUSBHIDOutput` |
| `CH9350Input`, `CH9350Output` | `TinyHID.h` | ✓ | ✓ | ✓ | ✓ (serial adapter) | ✓ |
| `PS2KeyboardInput`, `PS2MouseInput` | `TinyHID.h` | ✓ | ✓ | ✓ | – | ✓ |
| `StreamInput`, `StreamOutput` | `TinyHID.h` | ✓ | ✓ | ✓ | ✓ (`PosixSerialStream`, `TcpClientStream`, `TcpServerStream`) | ✓ |
| `KeyboardTextSink` (barcode scanners) | `TinyHID.h` | ✓ | ✓ | ✓ | ✓ | ✓ |
| `PrintOutput` (debug) | `TinyHID.h` | ✓ | ✓ | ✓ | ✓ | ✓ |
| `CallbackOutput` (your own code) | `TinyHID.h` | ✓ | ✓ | ✓ | ✓ | ✓ |

Nano 33 BLE: `ArduinoBLEHIDOutput` stores the pairing keys of up to 4 hosts in the internal flash (Mbed KVStore), so a paired host reconnects after a reset. Uploading a sketch can erase them; then remove the device on the host and pair again. `clearBonds()` forgets all hosts. BLE input is not available yet, see [Potential improvements](improvements.md#arduino-nano-33-ble--ble-sense-nrf52840-mbed-core).

Linux only (`TinyHID.h`): `LinuxMatchInput` (devices by path, Bluetooth address, id or name), `LinuxEvdevInput`, `LinuxHidrawInput` and `LinuxUInputOutput` (virtual input devices via `/dev/uinput`).

ESP32-C3/C6/H2: BLE, CH9350 and Stream. The original ESP32 has no native USB: use a CH9350 module for USB. See [Arduino ESP32](#arduino-esp32) for the restrictions of the Arduino core.

## Board settings

- __ESP32-S2/S3/P4 with USB:__ "USB Mode: USB-OTG (TinyUSB)". The OTG port is either a USB device (`USBHIDOutput`) or a USB host (`USBHIDInput`), not both. Log output then goes to `Serial0` (UART)
- __BLE on ESP32:__ install [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) 2.x
- __RP2040/RP2350 USB device:__ "USB Stack: Adafruit TinyUSB"
- __RP2040/RP2350 USB host:__ "USB Stack: Adafruit TinyUSB Host (native)", or a second port with the [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB) library (`setPioPins()`, see `usb-host-to-usb`)
- __Pico W / Pico 2 W Bluetooth:__ "IP/Bluetooth Stack: IPv4 + Bluetooth". `PicoBTHIDInput`/`PicoBLEHIDInput` connect to one device and need it in pairing mode at each start (limitation of the core's BluetoothHIDMaster); an input cannot be combined with an output (`PicoBTHIDOutput`, `PicoBLEHIDOutput`)
- __Bluetooth Classic on the ESP32:__ needs an ESP-IDF build, see [Arduino ESP32](#arduino-esp32)

## Pico W: BTstack and TinyUSB

Note for the Pico W: the headers of BTstack and Adafruit TinyUSB cannot be included in the same `.cpp` file (both define `hid_report_type_t`). If a sketch uses Bluetooth or BLE together with USB, put the Bluetooth object (`TinyHID/BLEHIDInput.h`, `TinyHID/BTHIDInput.h` ...) in its own `.cpp` file and use it through `HIDInput&`/`HIDOutput&` (see [examples/bt-to-usb](../examples/bt-to-usb)); including both in one file stops with an `#error` that says so. A Bluetooth/BLE input and a Bluetooth/BLE output cannot be used together on the Pico W, so including both headers also stops with an `#error`. `TinyHID/USBHIDInput.h` defines the TinyUSB host callbacks on RP2040, so include it in only one file.

## Arduino ESP32

The precompiled libraries of the Arduino core (arduino-esp32 3.x) fix the Bluetooth and USB configuration, so not everything the chips can do is available in an Arduino sketch:

| Chip | Bluetooth in Arduino | USB in Arduino |
|---|---|---|
| ESP32 | BLE input and output (NimBLE-Arduino). Classic HID only with an ESP-IDF build | none: use a CH9350 module |
| ESP32-S2 | no Bluetooth radio | device or host (USB-OTG) |
| ESP32-S3 | BLE input and output | device or host (USB-OTG), not both |
| ESP32-C3 / C6 / H2 | BLE input and output | none (the USB port is a fixed serial/JTAG port): use a CH9350 module |
| ESP32-P4 | no Bluetooth radio of its own (not supported) | device or host (USB-OTG) |

- __Bluetooth Classic HID:__ the HID host and device profiles (`CONFIG_BT_HID_HOST_ENABLED`, `CONFIG_BT_HID_DEVICE_ENABLED`) are not compiled into the Arduino libraries, and they cannot be enabled from a sketch. `IdfBTHIDInput` / `IdfBTHIDOutput` therefore need an ESP-IDF build (pure ESP-IDF as in `examples/idf-classic-bt`, or Arduino as an ESP-IDF component) with these options in `sdkconfig`. Only the original ESP32 has Bluetooth Classic.
- __BLE uses NimBLE-Arduino 2.x__, not the BLE library of the core. Do not use the core's `BLEDevice` or `BluetoothSerial` in the same sketch: NimBLE-Arduino releases the memory of the Classic Bluetooth controller at start, and the two BLE stacks cannot run together.
- __BLE input and output together__ work (NimBLE runs central and peripheral roles at the same time). NimBLE-Arduino allows 3 connections and 3 bonds by default (`CONFIG_BT_NIMBLE_MAX_CONNECTIONS`, `CONFIG_BT_NIMBLE_MAX_BONDS` in `nimconfig.h`); `NimBLEHIDInput` handles up to `THID_BLE_MAX_DEVICES` (3) devices.
- __USB-OTG (S2/S3/P4):__ needs the board setting "USB Mode: USB-OTG (TinyUSB)". The port is either a USB device (`USBHIDOutput`) or a USB host (`USBHIDInput`), chosen by the sketch; for host mode the port needs 5 V on VBUS. `Serial` is then the TinyUSB CDC port (device mode) or not available (host mode): log to `Serial0` (UART). Upload through the UART port or the bootloader (hold BOOT while resetting) when the sketch uses the port as host.
- __USB host:__ uses the USB host HID support of arduino-esp32 3.3 (hubs as far as the core supports them). Devices are switched to report protocol, so mice with 12/16 bit axes and extra buttons work.
- __No USB at all__ (ESP32, C3, C6, H2): a CH9350 module on a UART provides USB input (lower computer mode) and USB output to a PC (upper computer mode).
- __Tested:__ `NimBLEHIDOutput` (ESP32 as BLE device, Linux PC as host) and `NimBLEHIDInput` (ESP32 as BLE host, Linux PC with `thid-bridge --out ble` as device): pairing, bonding, keyboard and mouse reports. The other ESP32 ports are compile checked only.
