#pragma once
/**
 * @file StreamOutput.h
 * @brief Sends events as frames to any Arduino Print/Stream (Serial, WiFiClient, ...).
 */
#include "../core/HIDOutput.h"
#include "../core/Logger.h"
#include "FrameCodec.h"

namespace thid {

/**
 * @brief Writes every event as a COBS frame (see FrameCodec.h) to a Print.
 *
 * The receiving side uses StreamInput. A hello frame is written in begin() and a
 * heartbeat every setHeartbeat() ms, so the receiver can detect a lost link and
 * release all keys. All event types are forwarded, including raw passthrough.
 */
class StreamOutput : public HIDOutput {
 public:
  /// Writes the events as TinyHID frames to `out`.
  explicit StreamOutput(Print& out, const char* name = "stream-out") : out_(&out), name_(name) {}

  /// Interval of heartbeat frames in ms (0 = off). Default THID_STREAM_HEARTBEAT_MS.
  void setHeartbeat(uint32_t ms) { heartbeatMs_ = ms; }
  /// Only forward the event types in `mask` (default all).
  void setMask(uint16_t mask) { mask_ = mask; }
  /// Changes the destination (e.g. after a new TCP client connected).
  void setOutput(Print& out) { out_ = &out; }

  /// Sends the hello frame.
  bool begin() override {
    sendControl(wire::FrameHello, "TinyHID");
    lastSend_ = millis();
    return true;
  }

  /// Sends the heartbeat frame when due.
  void loop() override {
    if (heartbeatMs_ && millis() - lastSend_ >= heartbeatMs_) {
      sendControl(wire::FrameHeartbeat, nullptr);
    }
  }

  /// Returns the name given in the constructor.
  const char* name() const override { return name_; }
  /// Returns the selected event types.
  uint16_t supportedMask() const override { return mask_; }

  /// Sends the event as one frame.
  bool write(const HIDEvent& e) override {
    uint8_t buf[wire::MaxEncoded];
    size_t n = FrameCodec::encodeEvent(e, seq_++, buf);
    return n > 0 && send(buf, n);
  }

  /// Number of frames that could not be written completely.
  uint32_t errors() const { return errors_; }

 private:
  Print* out_;
  const char* name_;
  uint32_t heartbeatMs_ = THID_STREAM_HEARTBEAT_MS;
  uint16_t mask_ = kAllEvents;
  uint8_t seq_ = 0;
  uint32_t lastSend_ = 0;
  uint32_t errors_ = 0;

  void sendControl(uint8_t type, const char* text) {
    uint8_t buf[wire::MaxEncoded];
    size_t n = FrameCodec::encodeControl(type, seq_++, text, buf);
    send(buf, n);
  }

  bool send(const uint8_t* buf, size_t n) {
    lastSend_ = millis();
    size_t w = out_->write(buf, n);
    if (w != n) {
      errors_++;
      // a partial frame is discarded by the receiver at the next delimiter
      if (w > 0) out_->write((uint8_t)0);
      return false;
    }
    return true;
  }
};

}  // namespace thid
