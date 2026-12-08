#pragma once
/**
 * @file StreamInput.h
 * @brief Receives events written by a StreamOutput from any Arduino Stream.
 */
#include "../core/HIDInput.h"
#include "../core/Logger.h"
#include "FrameCodec.h"

namespace thid {

/**
 * @brief Reads frames from a Stream (non-blocking, in loop()) and emits the events.
 *
 * The device number of a received event combines the remote source and device
 * (`remoteSource << 4 | remoteDevice`), so devices of different remote inputs stay apart.
 * If no frame arrives for setTimeout() ms after the link was up, a ReleaseAll event is
 * emitted and isConnected() returns false.
 */
class StreamInput : public HIDInput {
 public:
  /// Reads TinyHID frames from `in`.
  explicit StreamInput(Stream& in, const char* name = "stream-in") : in_(&in), name_(name) {}

  /// Link timeout in ms (0 = off). Default THID_STREAM_TIMEOUT_MS.
  void setTimeout(uint32_t ms) { timeoutMs_ = ms; }
  /// Changes the source stream.
  void setInput(Stream& in) {
    in_ = &in;
    reader_.reset();
  }

  /// Resets the frame reader.
  bool begin() override {
    reader_.reset();
    return true;
  }

  /// Reads frames and emits their events; releases all keys on link timeout.
  void loop() override {
    int budget = THID_STREAM_READ_CHUNK;
    while (budget-- > 0 && in_->available() > 0) {
      int c = in_->read();
      if (c < 0) break;
      if (reader_.add((uint8_t)c)) handleFrame(reader_.frame(), reader_.frameSize());
    }
    if (connected_ && timeoutMs_ && millis() - lastFrame_ > timeoutMs_) {
      connected_ = false;
      THID_LOGGER.warning("%s: link timeout", name_);
      emit(HIDEvent::makeReleaseAll());
    }
  }

  /// Feeds bytes directly (instead of reading from the stream), e.g. from a UDP packet.
  void feed(const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; i++)
      if (reader_.add(data[i])) handleFrame(reader_.frame(), reader_.frameSize());
  }

  /// True while frames arrive.
  bool isConnected() const override { return connected_; }
  /// Returns the name given in the constructor.
  const char* name() const override { return name_; }

  /// Frames with CRC/format errors.
  uint32_t errors() const { return reader_.errors(); }
  /// Frames missing according to the sequence numbers.
  uint32_t lost() const { return lost_; }
  /// Valid frames received.
  uint32_t frames() const { return frames_; }

 private:
  Stream* in_;
  const char* name_;
  FrameReader reader_;
  uint32_t timeoutMs_ = THID_STREAM_TIMEOUT_MS;
  uint32_t lastFrame_ = 0;
  bool connected_ = false;
  bool haveSeq_ = false;
  uint8_t lastSeq_ = 0;
  uint32_t lost_ = 0;
  uint32_t frames_ = 0;

  void handleFrame(const uint8_t* f, size_t n) {
    HIDEvent e;
    uint8_t seq = 0, control = 0;
    FrameCodec::Result r = FrameCodec::decodeFrame(f, n, e, seq, control);
    if (r == FrameCodec::Result::Error) {
      reader_.countError();
      return;
    }
    frames_++;
    if (haveSeq_ && control != wire::FrameHello) {
      uint8_t expected = (uint8_t)(lastSeq_ + 1);
      if (seq != expected) lost_ += (uint8_t)(seq - expected);
    }
    haveSeq_ = true;
    lastSeq_ = seq;
    lastFrame_ = millis();
    if (!connected_) {
      connected_ = true;
      THID_LOGGER.info("%s: link up", name_);
    }
    if (r == FrameCodec::Result::Control) {
      if (control == wire::FrameHello) {
        // peer (re)started: forget whatever it had pressed
        emit(HIDEvent::makeReleaseAll());
      }
      return;
    }
    e.device = (uint8_t)(((e.source & 0x0F) << 4) | (e.device & 0x0F));
    emit(e);
  }
};

}  // namespace thid
