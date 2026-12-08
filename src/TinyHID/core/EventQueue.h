#pragma once
/**
 * @file EventQueue.h
 * @brief Fixed size, lock protected FIFO of HIDEvents.
 */
#include "HIDEvent.h"
#include "Lock.h"

namespace thid {

/**
 * @brief FIFO filled from input callbacks (any task/core) and drained by HIDBridge::loop().
 *
 * When the queue is full, a relative mouse movement is merged into the last queued
 * movement of the same device, so fast mouse moves do not push out key events;
 * other events are dropped and counted.
 */
template <size_t N = THID_QUEUE_SIZE>
class EventQueue {
 public:
  /// Adds an event; when full, merges mouse moves or drops the event (returns false).
  bool push(const HIDEvent& e) {
    LockGuard g(lock_);
    if (count_ == N) {
      if (mergeMouse(e)) return true;
      dropped_++;
      return false;
    }
    buf_[(head_ + count_) % N] = e;
    count_++;
    return true;
  }

  /// Takes the oldest event; returns false when the queue is empty.
  bool pop(HIDEvent& e) {
    LockGuard g(lock_);
    if (count_ == 0) return false;
    e = buf_[head_];
    head_ = (head_ + 1) % N;
    count_--;
    return true;
  }

  /// Number of queued events.
  size_t size() {
    LockGuard g(lock_);
    return count_;
  }
  /// Removes all queued events.
  void clear() {
    LockGuard g(lock_);
    head_ = count_ = 0;
  }
  /// Number of events that were dropped because the queue was full.
  uint32_t dropped() const { return dropped_; }
  /// Maximum number of queued events.
  static constexpr size_t capacity() { return N; }

 private:
  HIDEvent buf_[N];
  size_t head_ = 0;
  size_t count_ = 0;
  uint32_t dropped_ = 0;  // changed under the lock
  Lock lock_;

  static int16_t sat(int32_t v) { return (int16_t)(v > 32767 ? 32767 : (v < -32767 ? -32767 : v)); }

  bool mergeMouse(const HIDEvent& e) {
    if (e.type != EventType::Mouse || e.mouse.absolute) return false;
    HIDEvent& last = buf_[(head_ + count_ - 1) % N];
    if (last.type != EventType::Mouse || last.mouse.absolute || last.deviceKey() != e.deviceKey() ||
        last.mouse.buttons != e.mouse.buttons)
      return false;
    last.mouse.x = sat((int32_t)last.mouse.x + e.mouse.x);
    last.mouse.y = sat((int32_t)last.mouse.y + e.mouse.y);
    last.mouse.wheel = sat((int32_t)last.mouse.wheel + e.mouse.wheel);
    last.mouse.pan = sat((int32_t)last.mouse.pan + e.mouse.pan);
    return true;
  }
};

}  // namespace thid
