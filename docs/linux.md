# Linux

The library builds with CMake and runs on Linux (no Arduino core needed; a small replacement for `Print`, `Stream` and `millis()` is included).

```
cmake -B build && cmake --build build
ctest --test-dir build                 # unit tests
sudo ./build/test_linux                # including the uinput/uhid kernel tests
```

## thid-bridge command line tool

`thid-bridge` ([tools/thid-bridge](../tools/thid-bridge)) makes a Linux PC a bridge node. It is built with the library; `cmake --install build` installs it to `bin/` (and the udev rules to `share/thid-bridge/`).

```
thid-bridge --in SPEC ... --out SPEC ...     # every --in is routed to every --out
thid-bridge --list                           # evdev and hidraw devices (no root needed)
thid-bridge --help | --version
```

| Input | |
|---|---|
| `evdev:DEV[:grab]` | Linux input device; `grab`: exclusive, the desktop no longer sees it |
| `hidraw:DEV[:raw]` | hidraw device; `raw` also forwards report descriptor and reports |
| `serial:PATH[:BAUD]` | TinyHID frames from a serial port (default 115200) |
| `tcp:HOST:PORT` / `tcp-listen:PORT` | TinyHID frames over TCP (client / server) |
| `stdin` | TinyHID frames from stdin |
| `ch9350:PATH[:BAUD]` | CH9350 module in lower computer mode |

| Output | |
|---|---|
| `uinput` | virtual keyboard/mouse/gamepad (`/dev/uinput`) |
| `uhid` | virtual HID device with the TinyHID descriptor (`/dev/uhid`) |
| `uhid-raw` | recreates forwarded devices from their descriptors (raw passthrough) |
| `ble[:NAME][:agent]` | BLE keyboard/mouse/consumer control via BlueZ (default name `TinyHID`); `agent`: accept all pairing requests |
| `console` / `text` | prints the events / the typed text lines (barcode scanners) |
| `serial:PATH[:BAUD]`, `tcp:HOST:PORT`, `tcp-listen:PORT`, `stdout` | TinyHID frames |
| `ch9350:PATH[:BAUD][:abs]` | CH9350 module in upper computer mode (states 2/3) |

`DEV` selects the device:

| `DEV` | Example | Selects |
|---|---|---|
| path | `/dev/input/event3`, `/dev/hidraw2` | this node (reopened when it comes back) |
| Bluetooth address | `AA:BB:CC:DD:EE:FF` | all nodes of this Bluetooth device |
| `id=VID:PID` | `id=046d:c52b` | all nodes with this vendor/product id |
| text | `"MX Master"` | all nodes whose name contains the text (case insensitive) |

Except for paths, all matching nodes are used (a Bluetooth keyboard often has separate keyboard, mouse and consumer nodes), and devices that appear later are picked up: a Bluetooth device that reconnects under a new `/dev/input/eventN` works again without restarting. While a device is gone, its keys are released. `--list` shows path, bus, vendor:product, Bluetooth address and name of every device. In your own programs the same is available as `LinuxMatchInput` (`TinyHID/linux/LinuxDeviceFinder.h`).

Examples:

```
thid-bridge --in "evdev:MX Keys:grab" --out tcp:192.168.1.30:7000   # PC keyboard -> board over WiFi
thid-bridge --in evdev:AA:BB:CC:DD:EE:FF --out serial:/dev/ttyUSB0:921600   # Bluetooth mouse -> board (e.g. serial-to-ble)
thid-bridge --in tcp-listen:7000 --out uinput                         # board -> virtual devices on the PC
thid-bridge --in ch9350:/dev/ttyUSB0 --out console --out text         # CH9350 on a USB serial adapter
thid-bridge --in hidraw:/dev/hidraw2:raw --out serial:/dev/ttyACM0:921600   # raw passthrough
```

__Bluetooth input:__ Bluetooth keyboards, mice and gamepads (BLE and Classic) are paired with the normal Linux tools (`bluetoothctl`, desktop settings); BlueZ then creates evdev/hidraw nodes, which `thid-bridge` reads like any other device.

__BLE output:__ `--out ble` makes the PC a BLE HID device (HID over GATT): it registers the HID, Battery and Device Information services and an advertisement with BlueZ over D-Bus. Phones, tablets, other PCs or a board with `BLEHIDInput` connect to it like to a BLE keyboard. For example, forward the PC keyboard and mouse to a tablet:

```
thid-bridge --in "evdev:Apple Internal Keyboard:grab" --in evdev:id=046d:c05f --out ble:MyKeyboard
```

- Needs BlueZ 5.50 or newer and `libdbus-1-dev` at build time (CMake option `THID_WITH_DBUS`, on by default when found). No root needed: BlueZ allows every user to register GATT applications.
- The adapter must be powered and pairable (`bluetoothctl power on`, `pairable on`). Pairing is confirmed by the desktop's pairing agent; on a headless system use `ble:NAME:agent`, which accepts every pairing request without a PIN while `thid-bridge` runs.
- The reports require an encrypted (paired) link, as HID hosts expect. After changing the descriptor parts, remove the pairing on the host, since hosts cache the services.
- When `thid-bridge` stops, it disconnects the connected hosts, so they reconnect (without pairing again) when it is started the next time.
- Bluetooth Classic HID output is not supported on Linux.
- In your own programs: `BLEHIDOutput` from `TinyHID/BLEHIDOutput.h` (`LinuxBLEHIDOutput`, not included by `TinyHID.h`; link with `-ldbus-1`).

__Permissions:__ `/dev/input/event*` and `/dev/hidraw*` need root or the group `input`; `/dev/uinput` and `/dev/uhid` need root or a udev rule. [70-thid-bridge.rules](../tools/thid-bridge/70-thid-bridge.rules) gives the group `input` access to all of them (instructions in the file). Members of `input` can read every keystroke and inject input, so only add trusted users.
