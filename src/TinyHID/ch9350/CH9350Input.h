#pragma once
/**
 * @file CH9350Input.h
 * @brief USB keyboards, mice and barcode scanners via a CH9350L module in lower computer mode.
 */
#include "../core/HIDInput.h"
#include "../core/HIDReportParser.h"
#include "../core/Logger.h"
#include "CH9350Protocol.h"

namespace thid {

/**
 * @brief Reads a CH9350L in lower computer mode (SEL high, the default) from a serial port.
 *
 * Connect the module TX to the board RX (and module RX to board TX for state 0), 115200 baud 8N1.
 * Supported working states:
 * - state 0 (default, S0/S1 open): standalone use; the module sends 0x88 key value frames
 *   with the original reports of both USB ports. The status requests of the module are
 *   answered so it stops repeating them.
 * - state 1: 0x83 key value frames (data with a leading id byte).
 * - states 2/3/4 (S0/S1 pins): 0x01 keyboard, 0x02 relative and 0x04 absolute mouse frames.
 *
 * Keyboards in BIOS (boot) layout are exact. Mice in HID report protocol have a device
 * specific layout the module does not describe: setMouseLayout() selects how they are
 * decoded; with setRawEvents(true) the original data is also emitted as Raw events.
 */
class CH9350Input : public HIDInput {
 public:
  /// Layout of mouse data in key value frames.
  enum class MouseLayout : uint8_t {
    Auto,     ///< BIOS flag or up to 5 bytes: 8 bit; 6 or more bytes: 16 bit X/Y
    Boot8,    ///< buttons, x8, y8, wheel8 [, pan8]
    Report16  ///< buttons, x16, y16, wheel8 [, pan8]
  };

  /// Reads the module's frames from `serial` (115200 baud by default).
  explicit CH9350Input(Stream& serial, const char* name = "ch9350-in") : io_(&serial), name_(name) {}

  /// Answer status requests in state 0 (default true). Set false if an upper module is attached as well.
  void setStandalone(bool on) { standalone_ = on; }
  /// Selects how mouse data in HID report protocol is decoded.
  void setMouseLayout(MouseLayout l) { mouseLayout_ = l; }
  /// Also emit the original data of key value frames as Raw events.
  void setRawEvents(bool on) { raw_ = on; }
  /// Keyboard LED state (bit0 Num, bit1 Caps, bit2 Scroll) sent in the status reply.
  void setKeyboardLeds(uint8_t leds) { leds_ = leds & 0x07; }

  /// Resets the frame parser.
  bool begin() override {
    parser_.reset();
    return true;
  }

  /// Reads the module's frames and emits the decoded events.
  void loop() override {
    int budget = THID_STREAM_READ_CHUNK;
    while (budget-- > 0 && io_->available() > 0) {
      int c = io_->read();
      if (c < 0) break;
      if (parser_.add((uint8_t)c)) handleFrame(parser_.cmd(), parser_.data(), parser_.size());
    }
  }

  /// Feeds bytes directly (tests, or data that arrives another way).
  void feed(const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; i++)
      if (parser_.add(data[i])) handleFrame(parser_.cmd(), parser_.data(), parser_.size());
  }

  /// True once a frame was received from the module.
  bool isConnected() const override { return seen_ != 0; }
  /// Returns the name given in the constructor.
  const char* name() const override { return name_; }
  /// Frames with framing or checksum errors.
  uint32_t errors() const { return parser_.errors() + checksumErrors_; }

 private:
  Stream* io_;
  const char* name_;
  ch9350proto::FrameParser parser_;
  bool standalone_ = true;
  bool raw_ = false;
  MouseLayout mouseLayout_ = MouseLayout::Auto;
  uint8_t leds_ = 0xFF;  // 0xFF: do not change
  uint8_t seen_ = 0;     // bit per device: DeviceAdded sent
  uint32_t checksumErrors_ = 0;

  void handleFrame(uint8_t cmd, const uint8_t* d, size_t n) {
    switch (cmd) {
      case ch9350proto::CmdStatusRequest:
        if (standalone_) {
          uint8_t reply[sizeof(ch9350proto::ReplyStandalone)];
          memcpy(reply, ch9350proto::ReplyStandalone, sizeof(reply));
          reply[7] = leds_;
          io_->write(reply, sizeof(reply));
        }
        break;
      case ch9350proto::CmdKeyValue:
      case ch9350proto::CmdKeyValueState0:
        handleKeyValue(cmd, d, n);
        break;
      case ch9350proto::CmdKeyboard: {
        added(0, KindKeyboard);
        HIDEvent e;
        if (HIDReportParser::decodeBootKeyboard(d, n, &e, 1, 0)) emit(e);
        break;
      }
      case ch9350proto::CmdMouseRel:
        added(0, KindMouse);
        emit(HIDEvent::makeMouse(d[0], (int8_t)d[1], (int8_t)d[2], (int8_t)d[3], 0, 0));
        break;
      case ch9350proto::CmdMouseAbs: {
        added(0, KindMouse);
        int32_t x = d[2] | (d[3] << 8), y = d[4] | (d[5] << 8);
        emit(HIDEvent::makeAbsMouse(d[1], HIDReportParser::scalePosition(x, 0, 0x3FF),
                                    HIDReportParser::scalePosition(y, 0, 0x3FF), (int8_t)d[6], 0));
        break;
      }
      case ch9350proto::CmdDisconnect:
        THID_LOGGER.info("%s: device disconnected", name_);
        for (uint8_t dev = 0; dev < 2; dev++)
          if (seen_ & (1u << dev)) emit(HIDEvent::makeDeviceRemoved(dev));
        seen_ = 0;
        break;
      default:
        break;
    }
  }

  void added(uint8_t device, uint8_t kinds) {
    if (seen_ & (1u << device)) return;
    seen_ |= (uint8_t)(1u << device);
    emit(HIDEvent::makeDeviceAdded(Transport::CH9350, kinds, 0, 0, device ? "CH9350 port 2" : "CH9350 port 1",
                                   device));
  }

  void handleKeyValue(uint8_t cmd, const uint8_t* d, size_t n) {
    uint8_t flag;
    const uint8_t* p;
    size_t len;
    if (!ch9350proto::checkKeyValueFrame(d, n, flag, p, len)) {
      checksumErrors_++;
      return;
    }
    uint8_t dev = ch9350proto::flagPort(flag);
    if (raw_) emit(HIDEvent::makeRaw(0, p, len, dev));
    // state 1 data starts with an id byte
    if (cmd == ch9350proto::CmdKeyValue && len > 0) {
      p++;
      len--;
    }
    switch (ch9350proto::flagKind(flag)) {
      case ch9350proto::FlagKeyboard: {
        added(dev, KindKeyboard);
        if (len == 9) {  // report id + boot report
          p++;
          len--;
        }
        HIDEvent e;
        if (len >= 8 && HIDReportParser::decodeBootKeyboard(p, len, &e, 1, dev)) emit(e);
        break;
      }
      case ch9350proto::FlagMouse:
        added(dev, KindMouse);
        decodeMouse(flag, p, len, dev);
        break;
      case ch9350proto::FlagMultimedia: {
        added(dev, KindConsumer);
        // usually report id + 16 bit usage
        uint16_t u = 0;
        if (len >= 3) u = (uint16_t)(p[1] | (p[2] << 8));
        else if (len == 2) u = (uint16_t)(p[0] | (p[1] << 8));
        emit(HIDEvent::makeConsumer(u, dev));
        break;
      }
      default:
        break;
    }
  }

  void decodeMouse(uint8_t flag, const uint8_t* p, size_t len, uint8_t dev) {
    if (len < 3) return;
    bool wide = mouseLayout_ == MouseLayout::Report16 ||
                (mouseLayout_ == MouseLayout::Auto && !ch9350proto::flagBios(flag) && len >= 6);
    if (!wide) {
      emit(HIDEvent::makeMouse(p[0], (int8_t)p[1], (int8_t)p[2], len > 3 ? (int8_t)p[3] : 0,
                               len > 4 ? (int8_t)p[4] : 0, dev));
      return;
    }
    if (len < 5) return;
    int16_t x = (int16_t)(p[1] | (p[2] << 8));
    int16_t y = (int16_t)(p[3] | (p[4] << 8));
    emit(HIDEvent::makeMouse(p[0], x, y, len > 5 ? (int8_t)p[5] : 0, len > 6 ? (int8_t)p[6] : 0, dev));
  }
};

}  // namespace thid
