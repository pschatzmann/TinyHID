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
- __USB host:__ uses the USB host HID support of arduino-esp32 3.3 (TinyUSB, hubs as far as the core supports them). Devices are switched to report protocol, so mice with 12/16 bit axes and extra buttons work. Low-speed devices behind a hub are not detected: see [ESP32 USB host](#esp32-usb-host).
- __No USB at all__ (ESP32, C3, C6, H2): a CH9350 module on a UART provides USB input (lower computer mode) and USB output to a PC (upper computer mode).
- __Tested:__ `NimBLEHIDOutput` (ESP32 as BLE device, Linux PC as host) and `NimBLEHIDInput` (ESP32 as BLE host, Linux PC with `thid-bridge --out ble` as device): pairing, bonding, keyboard and mouse reports. `Esp32USBHIDInput` on an ESP32-S3 (arduino-esp32 3.3.12): the host starts and detects a hub; a low-speed mouse behind the hub is not detected (see [ESP32 USB host](#esp32-usb-host)). The other ESP32 ports are compile checked only.

### ESP32 USB host

`Esp32USBHIDInput` (`USBHIDInput`) makes the USB-OTG port of an ESP32-S2, S3 or P4 a USB host. The core's USB stack (TinyUSB, precompiled in the Arduino libraries) detects the devices; TinyHID only sees a device after the core has set it up.

__Board settings:__ "USB Mode: USB-OTG (TinyUSB)" and "USB CDC On Boot: Disabled" (arduino-cli: `USBMode=default,CDCOnBoot=default`).

__One port, two roles:__ on most S3 boards the USB-C connector is the only native USB port. The same connector is used for the upload (the board is a USB device, the PC the host) and for the keyboard or mouse (the board is the host). When the sketch starts the host (`bridge.begin()`), the port switches over: the board disappears from the PC, and `Serial` (USB) is no longer available. Consequences:

- Logging: use `Serial0` (UART pins, or the UART-to-USB chip of the board if it has one), or show the state on the display.
- Upload: connect the board to the PC and start the bootloader (hold BOOT, press RESET, release BOOT). After the upload press RESET: the sketch starts and the port is a host again.

__Wiring:__

```
board USB-C ── OTG adapter or OTG hub ── keyboard / mouse
```

- The host must supply 5 V on VBUS. Many boards do not drive VBUS from their USB-C connector: use a powered OTG hub, or a powered OTG adapter.
- A powered hub must not also have a data connection to a PC: an OTG hub whose power input is plugged into a computer may pass the data through, and the PC becomes the host of the devices (check with `lsusb` on the PC: the keyboard or mouse must not be listed). Power the hub from a charger, a battery or with a charge-only cable.

__Speeds and hubs:__ the ESP32-S2/S3 are full-speed hosts (12 Mbit/s); the P4 also has a high-speed port.

| Device | Directly on the port | Behind a hub |
|---|---|---|
| Full-speed (12 Mbit/s): most wireless receivers (2.4 GHz dongles, Logitech Unifying), many keyboards and gamepads | yes | yes |
| Low-speed (1.5 Mbit/s): most simple wired mice, many simple keyboards | yes | __no__ (arduino-esp32 3.3.12, TinyUSB 0.21) |

A low-speed device behind a hub needs the host to talk to it through the hub with preamble packets. The S2/S3 controller has the setting for it (the low-speed bit of the host channels), but the TinyUSB host of the Arduino core does not detect such a device: on an ESP32-S3 the hub (a USB 2.0 hub, `214b:7250`) is detected, the low-speed mouse behind it (`1c4f:0003`) is not. This cannot be changed from a sketch or from TinyHID: it needs a patched TinyUSB in a rebuild of the core's libraries (esp32-arduino-lib-builder).

Alternatives for low-speed keyboards and mice:

- connect the device directly to the board (powered OTG adapter), without a hub;
- a [CH9350 module](ch9350.md) (`CH9350Input`): a USB host chip on a UART that handles low-speed devices and hubs itself; the native USB port stays free for the upload and `Serial`;
- a BLE keyboard or mouse (`NimBLEHIDInput`).

The speed of a device: on Linux `lsusb -t` (1.5M, 12M, 480M) or `cat /sys/bus/usb/devices/*/speed` with the device plugged into the PC.

__Diagnostics without a serial port:__ the TinyUSB host functions of the core tell which devices were detected, e.g. to show them on a display:

```cpp
#include "tusb.h"

// every detected device (hubs too): address, vendor:product, speed (L, F, H)
String usbDevices() {
  String out;
  for (uint8_t addr = 1; addr <= CFG_TUH_DEVICE_MAX + CFG_TUH_HUB; ++addr) {
    if (!tuh_mounted(addr)) continue;
    uint16_t vid = 0, pid = 0;
    tuh_vid_pid_get(addr, &vid, &pid);
    tusb_speed_t speed = tuh_speed_get(addr);
    char buf[24];
    snprintf(buf, sizeof(buf), "%u:%04x:%04x%c ", addr, vid, pid,
             speed == TUSB_SPEED_LOW ? 'L' : speed == TUSB_SPEED_HIGH ? 'H' : 'F');
    out += buf;
  }
  return out.length() ? out : String("nothing");
}
```

Hubs get the addresses after the devices (`CFG_TUH_DEVICE_MAX + 1` ...). What the result means:

- `nothing`: no device detected: VBUS (power), the OTG cable or adapter, or the host was not started (`bridge.begin()` returned false);
- only the hub: the devices behind it are not detected: low-speed devices (see above) or no power on the hub's ports;
- the device is listed but no `DeviceAdded` event arrives: the core did not bind an HID interface of it (e.g. a device without HID class, or more HID interfaces than `THID_USB_HOST_INTERFACES`).
