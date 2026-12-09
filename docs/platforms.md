# Platforms and Board Settings

## Supported inputs and outputs

| | ESP32 (Arduino) | ESP32-S2/S3/P4 | RP2040 / RP2350 | Linux |
|---|---|---|---|---|
| BLE input (host) | `NimBLEHIDInput` | `NimBLEHIDInput` (S3) | `PicoBTHIDInput(true)` (Pico W) | devices paired with BlueZ: `LinuxMatchInput` |
| BLE output (device) | `NimBLEHIDOutput` | `NimBLEHIDOutput` (S3) | `PicoBTHIDOutput(true)` (Pico W) | `LinuxBLEHIDOutput` (BlueZ) |
| Bluetooth Classic input | `IdfBTHIDInput` (ESP-IDF build) | – | `PicoBTHIDInput` (Pico W) | devices paired with BlueZ: `LinuxMatchInput` |
| Bluetooth Classic output | `IdfBTHIDOutput` (ESP-IDF build) | – | `PicoBTHIDOutput` (Pico W) | – |
| USB input (host) | via CH9350 | `Esp32USBHIDInput` | `TinyUSBHIDInput` (native or PIO-USB) | `LinuxEvdevInput`, `LinuxHidrawInput`, `LinuxMatchInput` |
| USB output (device) | via CH9350 | `Esp32USBHIDOutput` | `TinyUSBHIDOutput` | `LinuxUInputOutput`, `LinuxUHIDOutput` |
| CH9350 module | `CH9350Input`, `CH9350Output` | same | same | same (serial adapter) |
| PS/2 keyboard, mouse (input) | `PS2KeyboardInput`, `PS2MouseInput` | same | same | – |
| Stream (Serial, TCP ...) | `StreamInput`, `StreamOutput` | same | same | same (`PosixSerialStream`, `TcpClientStream`, `TcpServerStream`) |
| Text (barcode scanners) | `KeyboardTextSink` | same | same | same |
| Debug output | `PrintOutput` | same | same | same |
| Your own code | `CallbackOutput` | same | same | same |

ESP32-C3/C6/H2: BLE, CH9350 and Stream. The original ESP32 has no native USB: use a CH9350 module for USB. See [Arduino ESP32](#arduino-esp32) for the restrictions of the Arduino core.

## Board settings

- __ESP32-S2/S3/P4 with USB:__ "USB Mode: USB-OTG (TinyUSB)". The OTG port is either a USB device (`Esp32USBHIDOutput`) or a USB host (`Esp32USBHIDInput`), not both. Log output then goes to `Serial0` (UART)
- __BLE on ESP32:__ install [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) 2.x
- __RP2040/RP2350 USB device:__ "USB Stack: Adafruit TinyUSB"
- __RP2040/RP2350 USB host:__ "USB Stack: Adafruit TinyUSB Host (native)", or a second port with the [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB) library (`setPioPins()`, see `usb-host-to-usb`)
- __Pico W / Pico 2 W Bluetooth:__ "IP/Bluetooth Stack: IPv4 + Bluetooth". `PicoBTHIDInput` connects to one device and needs it in pairing mode at each start (limitation of the core's BluetoothHIDMaster); it cannot be combined with `PicoBTHIDOutput`
- __Bluetooth Classic on the ESP32:__ needs an ESP-IDF build, see [Arduino ESP32](#arduino-esp32)

## Pico W: BTstack and TinyUSB

Note for the Pico W: the headers of BTstack and Adafruit TinyUSB cannot be included in the same `.cpp` file (both define `hid_report_type_t`). If a sketch uses a Bluetooth port together with `TinyUSBHIDOutput`/`TinyUSBHIDInput`, put the Bluetooth object in its own `.cpp` file and use it through `HIDInput&`/`HIDOutput&` (see [examples/bt-to-usb](../examples/bt-to-usb)).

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
- __USB-OTG (S2/S3/P4):__ needs the board setting "USB Mode: USB-OTG (TinyUSB)". The port is either a USB device (`Esp32USBHIDOutput`) or a USB host (`Esp32USBHIDInput`), chosen by the sketch; for host mode the port needs 5 V on VBUS. `Serial` is then the TinyUSB CDC port (device mode) or not available (host mode): log to `Serial0` (UART). Upload through the UART port or the bootloader (hold BOOT while resetting) when the sketch uses the port as host.
- __USB host:__ uses the USB host HID support of arduino-esp32 3.3 (hubs as far as the core supports them). Devices are switched to report protocol, so mice with 12/16 bit axes and extra buttons work.
- __No USB at all__ (ESP32, C3, C6, H2): a CH9350 module on a UART provides USB input (lower computer mode) and USB output to a PC (upper computer mode).
- __Tested:__ `NimBLEHIDOutput` (ESP32 as BLE device, Linux PC as host) and `NimBLEHIDInput` (ESP32 as BLE host, Linux PC with `thid-bridge --out ble` as device): pairing, bonding, keyboard and mouse reports. The other ESP32 ports are compile checked only.
