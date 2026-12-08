#pragma once
/**
 * @file Lock.h
 * @brief Small lock usable from tasks, other cores and (on the RP2040) interrupt context.
 */
#include "Platform.h"

#if THID_PLATFORM_ESP32
#include "freertos/FreeRTOS.h"
#elif THID_PLATFORM_RP2040
#include "pico/critical_section.h"
#else
#include <mutex>
#endif

namespace thid {

/**
 * @brief Short critical section; only hold it for a few instructions.
 *
 * ESP32: portMUX spinlock (safe across tasks and both cores).
 * RP2040/RP2350: pico-sdk critical_section (safe across cores and from IRQs, as
 * BTstack and TinyUSB callbacks can run there). Linux: std::mutex.
 */
class Lock {
 public:
  /// Creates an unlocked lock.
  Lock() {
#if THID_PLATFORM_RP2040
    critical_section_init(&cs_);
#endif
  }
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;

  /// Acquires the lock (waits if necessary).
  void lock() {
#if THID_PLATFORM_ESP32
    portENTER_CRITICAL_SAFE(&mux_);
#elif THID_PLATFORM_RP2040
    critical_section_enter_blocking(&cs_);
#else
    mutex_.lock();
#endif
  }
  /// Releases the lock.
  void unlock() {
#if THID_PLATFORM_ESP32
    portEXIT_CRITICAL_SAFE(&mux_);
#elif THID_PLATFORM_RP2040
    critical_section_exit(&cs_);
#else
    mutex_.unlock();
#endif
  }

 private:
#if THID_PLATFORM_ESP32
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
#elif THID_PLATFORM_RP2040
  critical_section_t cs_;
#else
  std::mutex mutex_;
#endif
};

/// RAII guard for Lock.
class LockGuard {
 public:
  /// Acquires `l`; it is released when the guard goes out of scope.
  explicit LockGuard(Lock& l) : l_(l) { l_.lock(); }
  ~LockGuard() { l_.unlock(); }

 private:
  Lock& l_;
};

}  // namespace thid
