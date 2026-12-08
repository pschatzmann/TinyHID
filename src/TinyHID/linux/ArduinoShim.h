#pragma once
/**
 * @file ArduinoShim.h
 * @brief Minimal Arduino API (Print, Stream, millis, delay, Serial) for building and
 * running the library on Linux without an Arduino core. Only used when ARDUINO is not defined.
 */
#if !defined(ARDUINO)

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <chrono>
#include <thread>

/// Milliseconds since the first call (monotonic clock).
inline unsigned long millis() {
  using namespace std::chrono;
  static const steady_clock::time_point start = steady_clock::now();
  return (unsigned long)duration_cast<milliseconds>(steady_clock::now() - start).count();
}

/// Microseconds since the first call (monotonic clock).
inline unsigned long micros() {
  using namespace std::chrono;
  static const steady_clock::time_point start = steady_clock::now();
  return (unsigned long)duration_cast<microseconds>(steady_clock::now() - start).count();
}

/// Waits `ms` milliseconds.
inline void delay(unsigned long ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
/// Lets other threads run.
inline void yield() { std::this_thread::yield(); }

/// Byte output like Arduino's Print.
class Print {
 public:
  virtual ~Print() = default;
  /// Writes one byte; returns the number of bytes written.
  virtual size_t write(uint8_t b) = 0;
  /// Writes `size` bytes; returns the number of bytes written.
  virtual size_t write(const uint8_t* buffer, size_t size) {
    size_t n = 0;
    while (size--) {
      if (write(*buffer++) == 0) break;
      n++;
    }
    return n;
  }
  /// Writes a C string.
  size_t write(const char* str) { return str ? write((const uint8_t*)str, strlen(str)) : 0; }
  /// Number of bytes that can be written without blocking.
  virtual int availableForWrite() { return 0; }
  /// Waits until all data is written.
  virtual void flush() {}

  /// Prints a C string.
  size_t print(const char* s) { return write(s); }
  /// Prints a character.
  size_t print(char c) { return write((uint8_t)c); }
  /// Prints a number.
  size_t print(long v) { return printf("%ld", v); }
  /// Prints a number.
  size_t print(int v) { return printf("%d", v); }
  /// Prints a number.
  size_t print(unsigned long v) { return printf("%lu", v); }
  /// Prints a number.
  size_t print(unsigned v) { return printf("%u", v); }
  /// Prints a number with 2 decimals.
  size_t print(double v) { return printf("%.2f", v); }
  /// Prints a line break.
  size_t println() { return write("\r\n"); }
  template <typename T>
  /// Prints a value followed by a line break.
  size_t println(T v) {
    size_t n = print(v);
    return n + println();
  }

  /// Prints a formatted string (at most 255 characters).
  size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) return 0;
    if ((size_t)n >= sizeof(buf)) n = sizeof(buf) - 1;
    return write((const uint8_t*)buf, (size_t)n);
  }
};

/// Byte input/output like Arduino's Stream.
class Stream : public Print {
 public:
  /// Number of bytes that can be read.
  virtual int available() = 0;
  /// Reads one byte; returns -1 if none is available.
  virtual int read() = 0;
  /// Returns the next byte without removing it, or -1.
  virtual int peek() = 0;

  /// Sets the timeout of readBytes() in milliseconds.
  void setTimeout(unsigned long ms) { timeout_ = ms; }
  /// Returns the timeout of readBytes() in milliseconds.
  unsigned long getTimeout() const { return timeout_; }

  /// Reads up to `length` bytes, waiting at most the timeout for each byte.
  virtual size_t readBytes(uint8_t* buffer, size_t length) {
    size_t n = 0;
    while (n < length) {
      int c = timedRead();
      if (c < 0) break;
      buffer[n++] = (uint8_t)c;
    }
    return n;
  }
  /// Reads up to `length` bytes; stops at the timeout.
  size_t readBytes(char* buffer, size_t length) { return readBytes((uint8_t*)buffer, length); }

 protected:
  /// Reads one byte, waiting up to the timeout; returns -1 on timeout.
  int timedRead() {
    unsigned long start = millis();
    do {
      int c = read();
      if (c >= 0) return c;
      yield();
    } while (millis() - start < timeout_);
    return -1;
  }
  unsigned long timeout_ = 1000;
};

/// Print/Stream on stdout (and stdin for reading), used as `Serial` on Linux.
class StdioSerial : public Stream {
 public:
  /// Does nothing (stdout needs no setup).
  void begin(unsigned long = 0) {}
  /// Always true.
  operator bool() const { return true; }
  /// Writes one byte to stdout.
  size_t write(uint8_t b) override { return fwrite(&b, 1, 1, stdout); }
  /// Writes `size` bytes to stdout.
  size_t write(const uint8_t* buffer, size_t size) override { return fwrite(buffer, 1, size, stdout); }
  using Print::write;
  /// Flushes stdout.
  void flush() override { fflush(stdout); }
  /// Always 0: reading is not supported.
  int available() override { return 0; }
  /// Always -1: reading is not supported.
  int read() override { return -1; }
  /// Always -1: reading is not supported.
  int peek() override { return -1; }
};

inline StdioSerial Serial;

#endif  // !ARDUINO
