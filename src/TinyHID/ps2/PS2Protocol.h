#pragma once
/**
 * @file PS2Protocol.h
 * @brief PS/2 keyboard and mouse protocol: commands, scan code set 2 and the decoders.
 *
 * Platform independent (also used by the Linux unit tests). The bit level transfer
 * over the clock and data lines is done by a PS2Link, e.g. PS2Port on Arduino.
 */
#include "../core/HIDEvent.h"

namespace thid {

/// Commands, responses and LED bits of the PS/2 keyboard and mouse protocol.
namespace ps2 {

constexpr uint8_t CmdReset = 0xFF;            ///< Reset and self test (keyboard and mouse).
constexpr uint8_t CmdSetLeds = 0xED;          ///< Keyboard: set the LEDs, followed by the LED bits.
constexpr uint8_t CmdEcho = 0xEE;             ///< Keyboard: answers with 0xEE.
constexpr uint8_t CmdEnableReporting = 0xF4;  ///< Mouse: start sending movement packets.
constexpr uint8_t CmdSetSampleRate = 0xF3;    ///< Mouse: set the sample rate, followed by the rate.
constexpr uint8_t CmdGetId = 0xF2;            ///< Mouse: answers with the device id (0, 3 or 4).
constexpr uint8_t CmdSetScaling11 = 0xE6;     ///< Mouse: 1:1 scaling (the default).

constexpr uint8_t Ack = 0xFA;       ///< Command accepted.
constexpr uint8_t Resend = 0xFE;    ///< Last byte was not received correctly.
constexpr uint8_t BatOk = 0xAA;     ///< Self test passed (sent after reset and power up).
constexpr uint8_t BatFail1 = 0xFC;  ///< Self test failed.
constexpr uint8_t BatFail2 = 0xFD;  ///< Self test failed.

constexpr uint8_t PrefixExtended = 0xE0;  ///< Scan code set 2: extended key follows.
constexpr uint8_t PrefixBreak = 0xF0;     ///< Scan code set 2: key release follows.
constexpr uint8_t PrefixPause = 0xE1;     ///< Scan code set 2: Pause key (8 byte sequence).

constexpr uint8_t LedScroll = 0x01;  ///< Bit of the Scroll Lock LED in CmdSetLeds.
constexpr uint8_t LedNum = 0x02;     ///< Bit of the Num Lock LED in CmdSetLeds.
constexpr uint8_t LedCaps = 0x04;    ///< Bit of the Caps Lock LED in CmdSetLeds.

constexpr uint8_t MouseIdStandard = 0;    ///< 3 byte packets, 3 buttons.
constexpr uint8_t MouseIdWheel = 3;       ///< IntelliMouse: 4 byte packets with wheel.
constexpr uint8_t MouseIdFiveButton = 4;  ///< IntelliMouse Explorer: wheel and buttons 4 and 5.

/// HID keyboard usage (page 0x07) of the scan codes 0x00..0x84 of set 2 without prefix.
static const uint8_t set2Usages[0x85] = {
    0x00, 0x42, 0x00, 0x3E, 0x3C, 0x3A, 0x3B, 0x45, 0x00, 0x43, 0x41, 0x3F, 0x3D, 0x2B, 0x35, 0x00,  // 00
    0x00, 0xE2, 0xE1, 0x88, 0xE0, 0x14, 0x1E, 0x00, 0x00, 0x00, 0x1D, 0x16, 0x04, 0x1A, 0x1F, 0x00,  // 10
    0x00, 0x06, 0x1B, 0x07, 0x08, 0x21, 0x20, 0x00, 0x00, 0x2C, 0x19, 0x09, 0x17, 0x15, 0x22, 0x00,  // 20
    0x00, 0x11, 0x05, 0x0B, 0x0A, 0x1C, 0x23, 0x00, 0x00, 0x00, 0x10, 0x0D, 0x18, 0x24, 0x25, 0x00,  // 30
    0x00, 0x36, 0x0E, 0x0C, 0x12, 0x27, 0x26, 0x00, 0x00, 0x37, 0x38, 0x0F, 0x33, 0x13, 0x2D, 0x00,  // 40
    0x00, 0x87, 0x34, 0x00, 0x2F, 0x2E, 0x00, 0x00, 0x39, 0xE5, 0x28, 0x30, 0x00, 0x31, 0x00, 0x00,  // 50
    0x00, 0x64, 0x00, 0x00, 0x8A, 0x00, 0x2A, 0x8B, 0x00, 0x59, 0x89, 0x5C, 0x5F, 0x00, 0x00, 0x00,  // 60
    0x62, 0x63, 0x5A, 0x5D, 0x5E, 0x60, 0x29, 0x53, 0x44, 0x57, 0x5B, 0x56, 0x55, 0x61, 0x47, 0x00,  // 70
    0x00, 0x00, 0x00, 0x40, 0x46,                                                                    // 80
};

/// HID keyboard usage of an extended (0xE0 prefixed) scan code, 0 if none.
inline uint8_t extendedUsage(uint8_t code) {
  switch (code) {
    case 0x11: return 0xE6;  // right Alt
    case 0x14: return 0xE4;  // right Ctrl
    case 0x1F: return 0xE3;  // left GUI
    case 0x27: return 0xE7;  // right GUI
    case 0x2F: return 0x65;  // Application (menu)
    case 0x4A: return 0x54;  // keypad /
    case 0x5A: return 0x58;  // keypad Enter
    case 0x69: return 0x4D;  // End
    case 0x6B: return 0x50;  // Left
    case 0x6C: return 0x4A;  // Home
    case 0x70: return 0x49;  // Insert
    case 0x71: return 0x4C;  // Delete
    case 0x72: return 0x51;  // Down
    case 0x74: return 0x4F;  // Right
    case 0x75: return 0x52;  // Up
    case 0x7A: return 0x4E;  // Page Down
    case 0x7C: return 0x46;  // Print Screen
    case 0x7D: return 0x4B;  // Page Up
    case 0x7E: return 0x48;  // Ctrl+Pause (Break)
    default: return 0;
  }
}

/// HID consumer usage (page 0x0C) of an extended scan code (multimedia keys), 0 if none.
inline uint16_t extendedConsumer(uint8_t code) {
  switch (code) {
    case 0x10: return 0x221;  // WWW search
    case 0x15: return 0x0B6;  // previous track
    case 0x18: return 0x22A;  // WWW favorites
    case 0x20: return 0x227;  // WWW refresh
    case 0x21: return 0x0EA;  // volume down
    case 0x23: return 0x0E2;  // mute
    case 0x28: return 0x226;  // WWW stop
    case 0x2B: return 0x192;  // calculator
    case 0x30: return 0x225;  // WWW forward
    case 0x32: return 0x0E9;  // volume up
    case 0x34: return 0x0CD;  // play/pause
    case 0x37: return 0x030;  // power
    case 0x38: return 0x224;  // WWW back
    case 0x3A: return 0x223;  // WWW home
    case 0x3B: return 0x0B7;  // stop
    case 0x3F: return 0x032;  // sleep
    case 0x40: return 0x194;  // my computer
    case 0x48: return 0x18A;  // mail
    case 0x4D: return 0x0B5;  // next track
    case 0x50: return 0x183;  // media select
    default: return 0;
  }
}

/// True for bytes a keyboard or mouse sends as response, not as scan code.
inline bool isResponse(uint8_t b) {
  return b == Ack || b == Resend || b == BatOk || b == BatFail1 || b == BatFail2 || b == CmdEcho || b == 0x00 ||
         b == 0xFF;
}

}  // namespace ps2

/**
 * @brief Byte level connection to one PS/2 device (clock and data line).
 *
 * PS2Port implements it with two GPIOs on Arduino; the unit tests use a simulated device.
 */
class PS2Link {
 public:
  virtual ~PS2Link() = default;
  /// Prepares the lines; returns false if that is not possible.
  virtual bool begin() = 0;
  /// Returns the next byte received from the device, or -1.
  virtual int read() = 0;
  /// Sends one byte to the device; false if the device did not clock it in or acknowledge it.
  virtual bool write(uint8_t b) = 0;
  /// Discards the received bytes that were not read yet.
  virtual void clear() {}
};

/**
 * @brief Turns the scan codes (set 2) of a PS/2 keyboard into Keyboard and Consumer events.
 *
 * Handles the 0xE0 and 0xF0 prefixes, the Pause sequence, Print Screen with its fake shifts,
 * typematic repeat (repeated make codes give no new event) and multimedia keys. The lock keys
 * toggle leds(), so the caller can update the keyboard LEDs.
 */
class PS2KeyboardDecoder {
 public:
  /// Adds one byte from the keyboard; writes up to 2 events to `out` and returns their number.
  int add(uint8_t b, HIDEvent out[2], uint8_t device = 0) {
    if (skip_ > 0) {  // rest of the Pause sequence
      skip_--;
      return 0;
    }
    if (b == ps2::PrefixExtended) {
      extended_ = true;
      return 0;
    }
    if (b == ps2::PrefixBreak) {
      release_ = true;
      return 0;
    }
    if (b == ps2::PrefixPause) {  // E1 14 77 E1 F0 14 F0 77: press and release at once
      skip_ = 7;
      extended_ = release_ = false;
      if (!press(0x48)) return 0;
      out[0] = HIDEvent::makeKeyboard(kb_.modifiers, kb_.keys, device);
      releaseKey(0x48);
      out[1] = HIDEvent::makeKeyboard(kb_.modifiers, kb_.keys, device);
      return 2;
    }
    bool ext = extended_, rel = release_;
    extended_ = release_ = false;
    if (b > 0x84 || b == 0) return 0;  // responses, not scan codes

    if (ext) {
      uint16_t c = ps2::extendedConsumer(b);
      if (c) {
        if (rel) {
          if (consumer_ != c) return 0;
          consumer_ = 0;
        } else {
          if (consumer_ == c) return 0;  // typematic repeat
          consumer_ = c;
        }
        out[0] = HIDEvent::makeConsumer(consumer_, device);
        return 1;
      }
    }
    uint8_t usage = ext ? ps2::extendedUsage(b) : ps2::set2Usages[b];
    if (!usage) return 0;  // also the fake shifts E0 12 / E0 59 around Print Screen
    bool changed = rel ? releaseKey(usage) : press(usage);
    if (!changed) return 0;
    if (!rel) {
      if (usage == 0x39) leds_ ^= ps2::LedCaps;
      if (usage == 0x53) leds_ ^= ps2::LedNum;
      if (usage == 0x47) leds_ ^= ps2::LedScroll;
      if (usage == 0x39 || usage == 0x53 || usage == 0x47) ledsChanged_ = true;
    }
    out[0] = HIDEvent::makeKeyboard(kb_.modifiers, kb_.keys, device);
    return 1;
  }

  /// Forgets a partly received scan code and releases all keys (e.g. after the keyboard was reset).
  void reset() {
    extended_ = release_ = false;
    skip_ = 0;
    kb_ = KeyboardData{};
    consumer_ = 0;
  }
  /// True when no multi byte scan code is in progress.
  bool idle() const { return !extended_ && !release_ && skip_ == 0; }
  /// Current key state.
  const KeyboardData& keyboard() const { return kb_; }
  /// LED state toggled by the lock keys (ps2::LedCaps, LedNum, LedScroll bits).
  uint8_t leds() const { return leds_; }
  /// Sets the LED state, e.g. from the host.
  void setLeds(uint8_t leds) { leds_ = leds & 0x07; }
  /// True once after a lock key changed leds().
  bool takeLedsChanged() {
    bool c = ledsChanged_;
    ledsChanged_ = false;
    return c;
  }

 private:
  KeyboardData kb_{};
  uint16_t consumer_ = 0;
  bool extended_ = false, release_ = false, ledsChanged_ = false;
  uint8_t skip_ = 0;
  uint8_t leds_ = 0;

  bool press(uint8_t usage) {
    if (usage >= 0xE0) {
      uint8_t bit = (uint8_t)(1u << (usage - 0xE0));
      if (kb_.modifiers & bit) return false;
      kb_.modifiers |= bit;
      return true;
    }
    for (uint8_t k : kb_.keys)
      if (k == usage) return false;  // typematic repeat
    for (uint8_t& k : kb_.keys)
      if (k == 0) {
        k = usage;
        return true;
      }
    return false;  // more than 6 keys: ignored
  }

  bool releaseKey(uint8_t usage) {
    if (usage >= 0xE0) {
      uint8_t bit = (uint8_t)(1u << (usage - 0xE0));
      if (!(kb_.modifiers & bit)) return false;
      kb_.modifiers &= (uint8_t)~bit;
      return true;
    }
    for (int i = 0; i < 6; i++)
      if (kb_.keys[i] == usage) {
        for (int j = i; j < 5; j++) kb_.keys[j] = kb_.keys[j + 1];
        kb_.keys[5] = 0;
        return true;
      }
    return false;
  }
};

/**
 * @brief Turns the movement packets of a PS/2 mouse into Mouse events.
 *
 * Standard mice send 3 byte packets; IntelliMouse compatible mice (id 3) add a wheel byte,
 * IntelliMouse Explorer mice (id 4) also buttons 4 and 5. Packets are synchronized with
 * bit 3 of the first byte, which is always set.
 */
class PS2MouseDecoder {
 public:
  /// Sets the device id reported by the mouse: selects the packet format.
  void setId(uint8_t id) {
    id_ = id;
    size_ = (id == ps2::MouseIdWheel || id == ps2::MouseIdFiveButton) ? 4 : 3;
    pos_ = 0;
  }
  /// Device id set with setId().
  uint8_t id() const { return id_; }
  /// Adds one byte; returns true when `out` holds the event of a complete packet.
  bool add(uint8_t b, HIDEvent& out, uint8_t device = 0) {
    if (pos_ == 0 && !(b & 0x08)) return false;  // not the first byte of a packet: resync
    buf_[pos_++] = b;
    if (pos_ < size_) return false;
    pos_ = 0;
    uint8_t s = buf_[0];
    int16_t dx = (int16_t)(buf_[1] - ((s & 0x10) ? 256 : 0));
    int16_t dy = (int16_t)(buf_[2] - ((s & 0x20) ? 256 : 0));
    uint8_t buttons = s & 0x07;  // left, right, middle: same bits as HID
    int16_t wheel = 0;
    if (id_ == ps2::MouseIdWheel) {
      wheel = (int16_t)-(int8_t)buf_[3];
    } else if (id_ == ps2::MouseIdFiveButton) {
      int8_t z = (int8_t)(buf_[3] << 4) >> 4;  // signed low nibble
      wheel = (int16_t)-z;
      if (buf_[3] & 0x10) buttons |= ButtonBack;
      if (buf_[3] & 0x20) buttons |= ButtonForward;
    }
    // PS/2: y positive is up, wheel positive is towards the user; HID: y positive is down, wheel up
    out = HIDEvent::makeMouse(buttons, dx, (int16_t)-dy, wheel, 0, device);
    return true;
  }
  /// True when the next byte starts a packet.
  bool atStart() const { return pos_ == 0; }
  /// Forgets a partly received packet.
  void reset() { pos_ = 0; }

 private:
  uint8_t buf_[4] = {0};
  uint8_t pos_ = 0, size_ = 3, id_ = 0;
};

}  // namespace thid
