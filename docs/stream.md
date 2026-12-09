# Forwarding over a Stream

`StreamOutput` writes the events to any `Print`, `StreamInput` reads them from any `Stream`:

```cpp
StreamOutput toOtherBoard(Serial1);   // board A
StreamInput fromOtherBoard(Serial1);  // board B
```

Any byte stream works: a UART, a `WiFiClient` (see the `ble-to-tcp` and `tcp-to-usb` examples), the USB serial port to a PC running `thid-bridge`, or `LoopbackStream`, which connects a `StreamOutput` and a `StreamInput` on the same board. For packet based transports (UDP, ESP-NOW ...) pass the received bytes to `StreamInput::feed()`.

## Behavior

- __Hello:__ `StreamOutput::begin()` sends a hello frame. The receiver then releases everything the sender had pressed before, e.g. after the sender restarted.
- __Heartbeat:__ when the sender has sent nothing for `THID_STREAM_HEARTBEAT_MS` (1 s, `setHeartbeat()`), it sends a heartbeat frame.
- __Link loss:__ when the receiver gets no frame for `THID_STREAM_TIMEOUT_MS` (3.5 s, `setTimeout()`), it emits `ReleaseAll`, so no key stays pressed, and `isConnected()` returns false until the next frame.
- __Errors:__ frames with a wrong CRC, version or length are skipped; the next frame is found at the next 0x00 byte. `StreamInput::errors()` counts them, `lost()` counts frames missing according to the sequence numbers, `frames()` the valid ones. A frame the sender could not write completely is cut off with a 0x00, so the receiver drops it (`StreamOutput::errors()`).
- __Devices:__ the receiver emits the events with `device = remote source << 4 | remote device`, so devices of different inputs on the sender stay apart. Both values must therefore be below 16.
- __Filter:__ `StreamOutput::setMask()` selects the forwarded event types, e.g. `kNormalizedEvents` to leave out the raw passthrough.

## Protocol

Each event is sent as one frame. The format is the same on all platforms, so boards and PCs can be mixed.

### Framing

A frame is [COBS](https://en.wikipedia.org/wiki/Consistent_Overhead_Byte_Stuffing) encoded and followed by a 0x00 byte. COBS removes all 0x00 bytes from the data, so 0x00 only appears as delimiter: a receiver that starts in the middle of a frame, or loses bytes, is in sync again after the next 0x00.

Before encoding, a frame looks like this (all multi byte values little endian):

| Offset | Size | Content |
|---|---|---|
| 0 | 1 | protocol version: 1 |
| 1 | 1 | frame type: event type (table below), 0x40 hello or 0x41 heartbeat |
| 2 | 1 | source: index of the input on the sender (0 for hello and heartbeat) |
| 3 | 1 | device: device of that input (0 for hello and heartbeat) |
| 4 | 1 | sequence number: +1 for every frame (also hello and heartbeat), wraps at 255 |
| 5 | n | payload, depends on the frame type |
| 5 + n | 2 | CRC-16/CCITT-FALSE of bytes 0 .. 4 + n |

CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF, no reflection, no final XOR (check value of "123456789": 0x29B1).

### Payloads

| Type | Event | Payload |
|---|---|---|
| 1 | Keyboard | modifiers (1), keys (6): the full key state, HID usages of page 0x07 |
| 2 | Mouse | buttons (1), absolute (1: 0 or 1), x (2), y (2), wheel (2), pan (2), signed; absolute x/y: 0..32767 |
| 3 | Consumer | usage (2): page 0x0C usage, 0 = released |
| 4 | Gamepad | axes X, Y, Z, Rx, Ry, Rz (6 × 2, signed, -32767..32767), hat (1: 0..7, 8 = centered), buttons (4: bit 0 = button 1) |
| 5 | Raw | report id (1), length (1, at most 64), report (length bytes) |
| 6 | Descriptor | offset (2), total size (2), length (1, at most 48), descriptor bytes (length) |
| 7 | DeviceAdded | transport (1), kinds (1), vid (2), pid (2), name length (1, at most 23), name (without 0) |
| 8 | DeviceRemoved | – |
| 9 | ReleaseAll | – |
| 0x40 | hello | optional text (the sender writes "TinyHID") |
| 0x41 | heartbeat | – |

- Modifier bits: 0 left Ctrl, 1 left Shift, 2 left Alt, 3 left GUI, 4 right Ctrl, 5 right Shift, 6 right Alt, 7 right GUI.
- Mouse buttons: bit 0 left, 1 right, 2 middle, 3 back, 4 forward. Relative y is positive downwards, wheel positive upwards.
- Transport: 0 unknown, 1 USB, 2 BLE, 3 Bluetooth Classic, 4 Stream, 5 CH9350, 6 Linux, 7 virtual, 8 PS/2. Kinds (bits): 1 keyboard, 2 mouse, 4 consumer, 8 gamepad.
- Raw and Descriptor carry the original reports and report descriptor of a device for raw passthrough. A descriptor is sent in chunks of up to 48 bytes, in order.
- A receiver ignores bytes after the defined payload, so later versions can append fields.

The largest frame is 73 bytes before and 75 bytes after encoding (with the default `THID_RAW_MAX` of 64).

### Example

Left Shift + A pressed on device 0 of input 0, sequence number 5:

```
frame   01 01 00 00 05 | 02 04 00 00 00 00 00 | 39 71
        version, type Keyboard, source, device, seq | modifiers, keys | CRC 0x7139

wire    03 01 01 01 04 05 02 04 01 01 01 01 03 39 71 00
```

### Other languages

The protocol is simple to implement elsewhere. A Python receiver for a serial port (pyserial):

```python
import serial, struct

def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc

def cobs_decode(data):
    out, i = bytearray(), 0
    while i < len(data):
        code = data[i]
        out += data[i + 1:i + code]
        i += code
        if code != 0xFF and i < len(data):
            out.append(0)
    return bytes(out)

port = serial.Serial("/dev/ttyUSB0", 921600)
buf = bytearray()
while True:
    b = port.read(1)
    if b != b"\x00":
        buf += b
        continue
    frame, buf = cobs_decode(bytes(buf)), bytearray()
    if len(frame) < 7 or frame[0] != 1 or crc16(frame[:-2]) != struct.unpack("<H", frame[-2:])[0]:
        continue  # broken frame
    ftype, source, device, seq = frame[1:5]
    payload = frame[5:-2]
    if ftype == 1:
        print("keyboard", hex(payload[0]), list(payload[1:7]))
    elif ftype == 2:
        buttons, absolute, x, y, wheel, pan = struct.unpack("<BBhhhh", payload[:10])
        print("mouse", buttons, x, y, wheel)
```

On a PC, `thid-bridge` reads and writes the protocol on serial ports, TCP and stdin/stdout (see [Linux](linux.md)), e.g. `thid-bridge --in serial:/dev/ttyUSB0:921600 --out console` prints the received events.
