# Forwarding over a Stream

`StreamOutput` writes the events to any `Print`, `StreamInput` reads them from any `Stream`:

```cpp
StreamOutput toOtherBoard(Serial1);   // board A
StreamInput fromOtherBoard(Serial1);  // board B
```

Each event is one frame: COBS encoded with a 0x00 delimiter, little endian, with sequence number and CRC-16 (format in [FrameCodec.h](../src/TinyHID/stream/FrameCodec.h)). Broken frames are skipped. The sender writes a hello frame at start and a heartbeat every second; if the receiver gets nothing for 3.5 s it releases all keys. `LoopbackStream` connects a `StreamOutput` and a `StreamInput` on the same board.
