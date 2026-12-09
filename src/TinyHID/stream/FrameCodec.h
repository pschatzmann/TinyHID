#pragma once
/**
 * @file FrameCodec.h
 * @brief Wire format of events sent over a Stream: COBS framed, CRC protected, little endian.
 *
 * Frame (before COBS encoding, terminated by a 0x00 byte on the wire):
 *
 * | byte | content |
 * |---|---|
 * | 0 | protocol version (1) |
 * | 1 | frame type: EventType value, or 0x40 hello / 0x41 heartbeat |
 * | 2 | source |
 * | 3 | device |
 * | 4 | sequence number |
 * | 5.. | payload (depends on type) |
 * | last 2 | CRC-16/CCITT-FALSE of all bytes before, little endian |
 */
#include "../core/HIDEvent.h"

namespace thid {

/// Constants of the stream protocol.
namespace wire {
constexpr uint8_t Version = 1;               ///< Protocol version sent in the frame header.
constexpr uint8_t FrameHello = 0x40;         ///< Frame type sent by StreamOutput::begin().
constexpr uint8_t FrameHeartbeat = 0x41;     ///< Frame type sent periodically to detect link loss.
constexpr size_t HeaderSize = 5;             ///< Bytes before the payload.
/// Largest payload: raw report (id, len, data) or descriptor chunk (offset, total, len, data).
constexpr size_t MaxPayload = (2 + THID_RAW_MAX) > (5 + kDescriptorChunk) ? (2 + THID_RAW_MAX) : (5 + kDescriptorChunk);
/// Largest frame before COBS encoding: header, payload and CRC-16.
constexpr size_t MaxFrame = HeaderSize + MaxPayload + 2;
/// COBS adds one byte per 254 plus one; plus the 0x00 delimiter.
constexpr size_t MaxEncoded = MaxFrame + MaxFrame / 254 + 2;
}  // namespace wire

/// CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF).
inline uint16_t crc16(const uint8_t* data, size_t len, uint16_t crc = 0xFFFF) {
  for (size_t i = 0; i < len; i++) {
    crc ^= (uint16_t)data[i] << 8;
    for (int b = 0; b < 8; b++) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
  }
  return crc;
}

/// COBS encodes `len` bytes; writes the result plus a 0x00 delimiter to `out`; returns bytes written.
inline size_t cobsEncode(const uint8_t* in, size_t len, uint8_t* out) {
  size_t codeIdx = 0, o = 1;
  uint8_t code = 1;
  for (size_t i = 0; i < len; i++) {
    if (in[i] == 0) {
      out[codeIdx] = code;
      codeIdx = o++;
      code = 1;
    } else {
      out[o++] = in[i];
      if (++code == 0xFF) {
        out[codeIdx] = code;
        codeIdx = o++;
        code = 1;
      }
    }
  }
  out[codeIdx] = code;
  out[o++] = 0;
  return o;
}

/// COBS decodes `len` bytes (without delimiter); returns decoded length or 0 on error.
inline size_t cobsDecode(const uint8_t* in, size_t len, uint8_t* out, size_t outSize) {
  size_t i = 0, o = 0;
  while (i < len) {
    uint8_t code = in[i++];
    if (code == 0) return 0;
    for (uint8_t k = 1; k < code; k++) {
      if (i >= len || o >= outSize) return 0;
      out[o++] = in[i++];
    }
    if (code != 0xFF && i < len) {
      if (o >= outSize) return 0;
      out[o++] = 0;
    }
  }
  return o;
}

/// Serializes events to frames and back.
class FrameCodec {
 public:
  /**
   * @brief Writes the COBS encoded frame of `e` (with delimiter) to `out`
   * (at least wire::MaxEncoded bytes). Returns the number of bytes, 0 if the event has no wire form.
   */
  static size_t encodeEvent(const HIDEvent& e, uint8_t seq, uint8_t* out) {
    uint8_t f[wire::MaxFrame];
    size_t n = 0;
    f[n++] = wire::Version;
    f[n++] = (uint8_t)e.type;
    f[n++] = e.source;
    f[n++] = e.device;
    f[n++] = seq;
    switch (e.type) {
      case EventType::Keyboard:
        f[n++] = e.keyboard.modifiers;
        memcpy(f + n, e.keyboard.keys, 6);
        n += 6;
        break;
      case EventType::Mouse:
        f[n++] = e.mouse.buttons;
        f[n++] = e.mouse.absolute;
        n += put16(f + n, e.mouse.x);
        n += put16(f + n, e.mouse.y);
        n += put16(f + n, e.mouse.wheel);
        n += put16(f + n, e.mouse.pan);
        break;
      case EventType::Consumer:
        n += put16(f + n, e.consumer.usage);
        break;
      case EventType::Gamepad:
        for (int i = 0; i < 6; i++) n += put16(f + n, e.gamepad.axes[i]);
        f[n++] = e.gamepad.hat;
        n += put32(f + n, e.gamepad.buttons);
        break;
      case EventType::Raw:
        f[n++] = e.raw.reportId;
        f[n++] = e.raw.len;
        memcpy(f + n, e.raw.data, e.raw.len);
        n += e.raw.len;
        break;
      case EventType::Descriptor:
        n += put16(f + n, e.descriptor.offset);
        n += put16(f + n, e.descriptor.total);
        f[n++] = e.descriptor.len;
        memcpy(f + n, e.descriptor.data, e.descriptor.len);
        n += e.descriptor.len;
        break;
      case EventType::DeviceAdded: {
        f[n++] = (uint8_t)e.info.transport;
        f[n++] = e.info.kinds;
        n += put16(f + n, e.info.vid);
        n += put16(f + n, e.info.pid);
        size_t len = strnlen(e.info.name, sizeof(e.info.name) - 1);
        f[n++] = (uint8_t)len;
        memcpy(f + n, e.info.name, len);
        n += len;
        break;
      }
      case EventType::DeviceRemoved:
      case EventType::ReleaseAll:
        break;
      default:
        return 0;
    }
    return finish(f, n, out);
  }

  /// Encodes a control frame (wire::FrameHello, wire::FrameHeartbeat) with an optional text payload.
  static size_t encodeControl(uint8_t type, uint8_t seq, const char* text, uint8_t* out) {
    uint8_t f[wire::MaxFrame];
    size_t n = 0;
    f[n++] = wire::Version;
    f[n++] = type;
    f[n++] = 0;
    f[n++] = 0;
    f[n++] = seq;
    if (text) {
      size_t len = strnlen(text, wire::MaxPayload);
      memcpy(f + n, text, len);
      n += len;
    }
    return finish(f, n, out);
  }

  /// Result of decodeFrame().
  enum class Result : uint8_t { Event, Control, Error };

  /**
   * @brief Decodes a frame (already COBS decoded, CRC included).
   * Returns Event and fills `e`, Control and sets `controlType`, or Error.
   */
  static Result decodeFrame(const uint8_t* f, size_t n, HIDEvent& e, uint8_t& seq, uint8_t& controlType) {
    if (n < wire::HeaderSize + 2) return Result::Error;
    uint16_t crc = (uint16_t)(f[n - 2] | (f[n - 1] << 8));
    if (crc16(f, n - 2) != crc) return Result::Error;
    n -= 2;
    if (f[0] != wire::Version) return Result::Error;
    uint8_t type = f[1];
    seq = f[4];
    if (type == wire::FrameHello || type == wire::FrameHeartbeat) {
      controlType = type;
      return Result::Control;
    }
    e = HIDEvent();
    e.type = (EventType)type;
    e.source = f[2];
    e.device = f[3];
    const uint8_t* p = f + wire::HeaderSize;
    size_t len = n - wire::HeaderSize;
    switch (e.type) {
      case EventType::Keyboard:
        if (len < 7) return Result::Error;
        e.keyboard.modifiers = p[0];
        memcpy(e.keyboard.keys, p + 1, 6);
        break;
      case EventType::Mouse:
        if (len < 10) return Result::Error;
        e.mouse.buttons = p[0];
        e.mouse.absolute = p[1];
        e.mouse.x = get16(p + 2);
        e.mouse.y = get16(p + 4);
        e.mouse.wheel = get16(p + 6);
        e.mouse.pan = get16(p + 8);
        break;
      case EventType::Consumer:
        if (len < 2) return Result::Error;
        e.consumer.usage = (uint16_t)get16(p);
        break;
      case EventType::Gamepad:
        if (len < 17) return Result::Error;
        for (int i = 0; i < 6; i++) e.gamepad.axes[i] = get16(p + 2 * i);
        e.gamepad.hat = p[12];
        e.gamepad.buttons = get32(p + 13);
        break;
      case EventType::Raw:
        if (len < 2 || p[1] > THID_RAW_MAX || len < (size_t)2 + p[1]) return Result::Error;
        e.raw.reportId = p[0];
        e.raw.len = p[1];
        memcpy(e.raw.data, p + 2, p[1]);
        break;
      case EventType::Descriptor:
        if (len < 5 || p[4] > kDescriptorChunk || len < (size_t)5 + p[4]) return Result::Error;
        e.descriptor.offset = (uint16_t)get16(p);
        e.descriptor.total = (uint16_t)get16(p + 2);
        e.descriptor.len = p[4];
        memcpy(e.descriptor.data, p + 5, p[4]);
        break;
      case EventType::DeviceAdded: {
        if (len < 7) return Result::Error;
        e.info.transport = (Transport)p[0];
        e.info.kinds = p[1];
        e.info.vid = (uint16_t)get16(p + 2);
        e.info.pid = (uint16_t)get16(p + 4);
        size_t nl = p[6];
        if (nl > sizeof(e.info.name) - 1 || len < 7 + nl) return Result::Error;
        memcpy(e.info.name, p + 7, nl);
        e.info.name[nl] = 0;
        break;
      }
      case EventType::DeviceRemoved:
      case EventType::ReleaseAll:
        break;
      default:
        return Result::Error;
    }
    return Result::Event;
  }

 private:
  static size_t put16(uint8_t* p, int32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    return 2;
  }
  static size_t put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
    return 4;
  }
  static int16_t get16(const uint8_t* p) { return (int16_t)(p[0] | (p[1] << 8)); }
  static uint32_t get32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
  }
  static size_t finish(uint8_t* f, size_t n, uint8_t* out) {
    uint16_t crc = crc16(f, n);
    f[n++] = (uint8_t)(crc & 0xFF);
    f[n++] = (uint8_t)(crc >> 8);
    return cobsEncode(f, n, out);
  }
};

/**
 * @brief Collects bytes from a stream and returns complete frames.
 * Garbage and broken frames are skipped up to the next 0x00 delimiter.
 */
class FrameReader {
 public:
  /// Adds a byte; returns true when a complete frame is available in frame()/frameSize().
  bool add(uint8_t b) {
    if (b != 0) {
      if (len_ < sizeof(buf_)) {
        buf_[len_++] = b;
      } else {
        overflow_ = true;
      }
      return false;
    }
    bool ok = false;
    if (len_ > 0 && !overflow_) {
      frameSize_ = cobsDecode(buf_, len_, frame_, sizeof(frame_));
      ok = frameSize_ > 0;
      if (!ok) errors_++;
    } else if (overflow_) {
      errors_++;
    }
    len_ = 0;
    overflow_ = false;
    return ok;
  }
  /// The last complete (decoded) frame.
  const uint8_t* frame() const { return frame_; }
  /// Length of the last complete frame.
  size_t frameSize() const { return frameSize_; }
  /// Number of broken frames so far.
  uint32_t errors() const { return errors_; }
  /// Counts a frame that was rejected by the caller.
  void countError() { errors_++; }
  /// Discards a partially received frame.
  void reset() {
    len_ = 0;
    overflow_ = false;
  }

 private:
  uint8_t buf_[wire::MaxEncoded];
  uint8_t frame_[wire::MaxFrame + 8];
  size_t len_ = 0;
  size_t frameSize_ = 0;
  bool overflow_ = false;
  uint32_t errors_ = 0;
};

}  // namespace thid
