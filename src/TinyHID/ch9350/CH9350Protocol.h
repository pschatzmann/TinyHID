#pragma once
/**
 * @file CH9350Protocol.h
 * @brief Serial protocol of the WCH CH9350L USB keyboard/mouse to UART chip
 * (from the CH9350 datasheet, chapter 7.2 "通讯协议").
 *
 * All frames start with 0x57 0xAB followed by a command byte:
 *
 * | cmd | direction | length after cmd | meaning |
 * |---|---|---|---|
 * | 0x01 | lower -> upper | 8 | keyboard report (states 2/3/4) |
 * | 0x02 | lower -> upper | 4 | relative mouse: buttons, x, y, wheel (state 2) |
 * | 0x04 | lower -> upper | 7 | absolute mouse: id 0x01, buttons, x16, y16 (0..0x3FF), wheel (states 3/4) |
 * | 0x10 | to upper | 4 | set VID/PID (little endian) |
 * | 0x12 | upper -> lower | 8 | reply: PID port1, PID port2, keyboard LEDs, state, status, version |
 * | 0x40 | to upper | 1 | switch working state (2/3/4) |
 * | 0x80 | lower -> upper | 1 | status change (states 2/3/4) |
 * | 0x81 | lower -> upper | id, len16, payload, id16, sum | device connection frame (states 0/1) |
 * | 0x82 | lower -> upper | 1 | status request 0xA0 \| IO bits (states 0/1, every 1 s) |
 * | 0x83 / 0x88 | lower -> upper | len, then len bytes | key value frame: flag, data, serial number, checksum |
 * | 0x84 | lower -> upper | 0 | reset delay |
 * | 0x85 | lower -> upper | 1 | working state change |
 * | 0x86 | lower -> upper | 0 | device disconnected |
 * | 0x87 | lower -> upper | 0 | version request |
 *
 * Key value frame flag byte (0x83/0x88): bits 5..4 01 keyboard, 10 mouse, 11 multimedia,
 * 00 other; bits 2..1 01 HID, 10 BIOS; bit 0 port (0 = port 1, 1 = port 2).
 * The checksum is the 8 bit sum of the data bytes and the serial number.
 */
#include "../core/Platform.h"

namespace thid {
/// Frame format, commands and frame parser of the CH9350L serial protocol.
namespace ch9350proto {

constexpr uint8_t Header0 = 0x57;  ///< First byte of every frame.
constexpr uint8_t Header1 = 0xAB;  ///< Second byte of every frame.

/// Command codes.
enum Command : uint8_t {
  CmdKeyboard = 0x01,
  CmdMouseRel = 0x02,
  CmdMouseAbs = 0x04,
  CmdSetVidPid = 0x10,
  CmdReply = 0x12,
  CmdSwitchState = 0x40,
  CmdStatusChange = 0x80,
  CmdDeviceConnect = 0x81,
  CmdStatusRequest = 0x82,
  CmdKeyValue = 0x83,
  CmdKeyValueState0 = 0x88,
  CmdResetDelay = 0x84,
  CmdStateChange = 0x85,
  CmdDisconnect = 0x86,
  CmdVersion = 0x87,
};

/// Kind bits (5..4) of the flag byte of a key value frame.
enum FlagKind : uint8_t { FlagOther = 0, FlagKeyboard = 1, FlagMouse = 2, FlagMultimedia = 3 };

/// Returns the kind (FlagKind) of a key value frame's flag byte.
inline uint8_t flagKind(uint8_t flag) { return (flag >> 4) & 0x03; }
/// True if the flag byte marks a device in boot (BIOS) protocol.
inline bool flagBios(uint8_t flag) { return ((flag >> 1) & 0x03) == 0x02; }
/// Returns the USB port (0 or 1) of a key value frame's flag byte.
inline uint8_t flagPort(uint8_t flag) { return flag & 0x01; }

/// Reply that makes a lower computer in state 0 stop sending status requests (datasheet 4.2).
static const uint8_t ReplyStandalone[11] = {0x57, 0xAB, 0x12, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x80, 0x00, 0x20};

/// Largest frame the parser accepts (0x81 frames can carry a descriptor).
#ifndef THID_CH9350_MAX_FRAME
#define THID_CH9350_MAX_FRAME 300
#endif

/**
 * @brief Splits the byte stream of a CH9350 into frames.
 * add() returns true when a complete frame is in cmd()/data()/size(); data() excludes header and cmd.
 */
class FrameParser {
 public:
  /// Adds one received byte; returns true when a complete frame is available.
  bool add(uint8_t b) {
    switch (state_) {
      case State::H0:
        if (b == Header0) state_ = State::H1;
        return false;
      case State::H1:
        if (b == Header1) state_ = State::Cmd;
        else state_ = b == Header0 ? State::H1 : State::H0;
        return false;
      case State::Cmd: {
        cmd_ = b;
        len_ = 0;
        int fixed = fixedLength(b);
        if (fixed == -1) {  // unknown command: resync
          errors_++;
          state_ = b == Header0 ? State::H1 : State::H0;
          return false;
        }
        if (fixed == -2) {  // variable: length byte(s) follow
          need_ = cmd_ == CmdDeviceConnect ? 3 : 1;
          state_ = State::Length;
          return false;
        }
        need_ = (size_t)fixed;
        if (need_ == 0) return complete();
        state_ = State::Data;
        return false;
      }
      case State::Length:
        if (!store(b)) return false;
        if (len_ < need_) return false;
        if (cmd_ == CmdDeviceConnect) {
          // id, payload length (little endian), payload, id16, checksum
          size_t payload = (size_t)buf_[1] | ((size_t)buf_[2] << 8);
          need_ = 3 + payload + 3;
        } else {
          need_ = 1 + (size_t)buf_[0];
        }
        if (need_ > sizeof(buf_)) {
          errors_++;
          state_ = State::H0;
          return false;
        }
        state_ = State::Data;
        return len_ >= need_ ? complete() : false;
      case State::Data:
        if (!store(b)) return false;
        return len_ >= need_ ? complete() : false;
    }
    return false;
  }

  /// Command byte of the last complete frame.
  uint8_t cmd() const { return cmd_; }
  /// Payload of the last complete frame (without header and command).
  const uint8_t* data() const { return buf_; }
  /// Payload length of the last complete frame.
  size_t size() const { return len_; }
  /// Number of broken frames so far.
  uint32_t errors() const { return errors_; }
  /// Discards a partially received frame.
  void reset() { state_ = State::H0; }

  /// Data length of a command: >= 0 fixed, -2 variable, -1 unknown.
  static int fixedLength(uint8_t cmd) {
    switch (cmd) {
      case CmdKeyboard: return 8;
      case CmdMouseRel: return 4;
      case CmdMouseAbs: return 7;
      case CmdSetVidPid: return 4;
      case CmdReply: return 8;
      case CmdSwitchState: return 1;
      case CmdStatusChange: return 1;
      case CmdStatusRequest: return 1;
      case CmdStateChange: return 1;
      case CmdResetDelay:
      case CmdDisconnect:
      case CmdVersion: return 0;
      case CmdKeyValue:
      case CmdKeyValueState0:
      case CmdDeviceConnect: return -2;
      default: return -1;
    }
  }

 private:
  /// Parser state: waiting for header byte 1/2, command, length or data.
  enum class State : uint8_t { H0, H1, Cmd, Length, Data };
  State state_ = State::H0;
  uint8_t cmd_ = 0;
  uint8_t buf_[THID_CH9350_MAX_FRAME];
  size_t len_ = 0;
  size_t need_ = 0;
  uint32_t errors_ = 0;

  bool store(uint8_t b) {
    if (len_ >= sizeof(buf_)) {
      errors_++;
      state_ = State::H0;
      return false;
    }
    buf_[len_++] = b;
    return true;
  }
  bool complete() {
    state_ = State::H0;
    return true;
  }
};

/**
 * @brief Checks a key value frame (0x83/0x88) as returned by FrameParser::data():
 * [len][flag][data...][serial][checksum]. On success `payload`/`payloadLen` point to the HID data.
 */
inline bool checkKeyValueFrame(const uint8_t* d, size_t n, uint8_t& flag, const uint8_t*& payload, size_t& payloadLen) {
  if (n < 4) return false;
  size_t len = d[0];  // flag + data + serial + checksum
  if (len < 3 || len + 1 != n) return false;
  flag = d[1];
  payload = d + 2;
  payloadLen = len - 3;
  uint8_t serial = d[n - 2];
  uint8_t sum = serial;
  for (size_t i = 0; i < payloadLen; i++) sum = (uint8_t)(sum + payload[i]);
  return sum == d[n - 1];
}

/// Builds a key value frame (for tests and for emulating a lower computer); returns its length.
inline size_t buildKeyValueFrame(uint8_t cmd, uint8_t flag, const uint8_t* data, size_t len, uint8_t serial,
                                 uint8_t* out) {
  size_t n = 0;
  out[n++] = Header0;
  out[n++] = Header1;
  out[n++] = cmd;
  out[n++] = (uint8_t)(len + 3);
  out[n++] = flag;
  uint8_t sum = serial;
  for (size_t i = 0; i < len; i++) {
    out[n++] = data[i];
    sum = (uint8_t)(sum + data[i]);
  }
  out[n++] = serial;
  out[n++] = sum;
  return n;
}

}  // namespace ch9350proto
}  // namespace thid
