#pragma once
/**
 * @file LoopbackStream.h
 * @brief In-memory Stream: what is written can be read back (same device forwarding, tests).
 */
#include "../core/Lock.h"
#include "../core/Platform.h"

namespace thid {

/**
 * @brief Ring buffer Stream: write() appends, read() takes from the front.
 *
 * Use one object as both the Print of a StreamOutput and the Stream of a StreamInput
 * to run the stream path on one device. Writes that do not fit are truncated.
 */
template <size_t N = 1024>
class LoopbackStream : public Stream {
 public:
  /// Writes one byte; returns 0 if the buffer is full.
  size_t write(uint8_t b) override { return write(&b, 1); }
  /// Writes up to `len` bytes; returns the number that fit into the buffer.
  size_t write(const uint8_t* data, size_t len) override {
    LockGuard g(lock_);
    size_t n = 0;
    while (n < len && count_ < N) {
      buf_[(head_ + count_) % N] = data[n++];
      count_++;
    }
    return n;
  }
  using Print::write;
  /// Free space in the buffer.
  int availableForWrite() override {
    LockGuard g(lock_);
    return (int)(N - count_);
  }
  /// Number of buffered bytes.
  int available() override {
    LockGuard g(lock_);
    return (int)count_;
  }
  /// Reads one byte; returns -1 if the buffer is empty.
  int read() override {
    LockGuard g(lock_);
    if (count_ == 0) return -1;
    uint8_t b = buf_[head_];
    head_ = (head_ + 1) % N;
    count_--;
    return b;
  }
  /// Returns the next byte without removing it, or -1.
  int peek() override {
    LockGuard g(lock_);
    return count_ ? buf_[head_] : -1;
  }
  /// Does nothing.
  void flush() override {}
  /// Discards all buffered bytes.
  void clear() {
    LockGuard g(lock_);
    head_ = count_ = 0;
  }

 private:
  uint8_t buf_[N];
  size_t head_ = 0;
  size_t count_ = 0;
  Lock lock_;
};

/**
 * @brief Two connected streams: what is written to a() is read from b() and vice versa.
 */
template <size_t N = 1024>
class StreamPair {
 public:
  /// One end of the pair: reads what the other end writes.
  class End : public Stream {
   public:
    /// Reads from `rx` and writes to `tx`.
    End(LoopbackStream<N>& rx, LoopbackStream<N>& tx) : rx_(rx), tx_(tx) {}
    /// Writes one byte to the other end.
    size_t write(uint8_t b) override { return tx_.write(b); }
    /// Writes `n` bytes to the other end.
    size_t write(const uint8_t* d, size_t n) override { return tx_.write(d, n); }
    using Print::write;
    /// Free space towards the other end.
    int availableForWrite() override { return tx_.availableForWrite(); }
    /// Number of bytes from the other end.
    int available() override { return rx_.available(); }
    /// Reads one byte from the other end; returns -1 if none.
    int read() override { return rx_.read(); }
    /// Returns the next byte without removing it, or -1.
    int peek() override { return rx_.peek(); }

   private:
    LoopbackStream<N>& rx_;
    LoopbackStream<N>& tx_;
  };

  /// First end of the pair.
  End& a() { return a_; }
  /// Second end of the pair.
  End& b() { return b_; }

 private:
  LoopbackStream<N> ab_, ba_;
  End a_{ba_, ab_};
  End b_{ab_, ba_};
};

}  // namespace thid
