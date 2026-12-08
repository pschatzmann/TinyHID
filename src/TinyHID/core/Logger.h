#pragma once
/**
 * @file Logger.h
 * @brief Printf-style logging through the global THID_LOGGER object.
 */
#include <stdarg.h>
#include <stdio.h>

#include "Platform.h"

#ifndef THID_PRINTF_FORMAT
#define THID_PRINTF_FORMAT(fmt, args) __attribute__((format(printf, fmt, args)))
#endif

namespace thid {

/**
 * @brief Printf-style logger with log levels; use the global THID_LOGGER object.
 *
 * Discards everything until begin() is called, so components can always log.
 * Each line is written as `[thid] <level letter> <text>`.
 */
class Logger {
 public:
  /// Severity of a log line; lines below the level set with begin() are discarded.
  enum class LogLevel : uint8_t { Debug, Info, Warning, Error };

  /// Lines of `level` and above are written to `out` (e.g. Serial).
  void begin(Print& out, LogLevel level = LogLevel::Info) {
    level_ = level;
    out_ = &out;
  }
  /// Stop logging.
  void end() { out_ = nullptr; }
  /// Sets the minimum level that is printed.
  void setLevel(LogLevel level) { level_ = level; }
  /// Returns the minimum level that is printed.
  LogLevel level() const { return level_; }
  /// True if lines of `level` are written somewhere.
  bool enabled(LogLevel level = LogLevel::Info) const { return out_ != nullptr && level >= level_; }

  /// Logs a printf style message at Debug level.
  void debug(const char* fmt, ...) THID_PRINTF_FORMAT(2, 3) {
    va_list ap;
    va_start(ap, fmt);
    vlog(LogLevel::Debug, fmt, ap);
    va_end(ap);
  }
  /// Logs a printf style message at Info level.
  void info(const char* fmt, ...) THID_PRINTF_FORMAT(2, 3) {
    va_list ap;
    va_start(ap, fmt);
    vlog(LogLevel::Info, fmt, ap);
    va_end(ap);
  }
  /// Logs a printf style message at Warning level.
  void warning(const char* fmt, ...) THID_PRINTF_FORMAT(2, 3) {
    va_list ap;
    va_start(ap, fmt);
    vlog(LogLevel::Warning, fmt, ap);
    va_end(ap);
  }
  /// Logs a printf style message at Error level.
  void error(const char* fmt, ...) THID_PRINTF_FORMAT(2, 3) {
    va_list ap;
    va_start(ap, fmt);
    vlog(LogLevel::Error, fmt, ap);
    va_end(ap);
  }

  /// Logs a message with a va_list.
  void vlog(LogLevel level, const char* fmt, va_list ap) {
    Print* out = out_;
    if (out == nullptr || level < level_) return;
    static const char letters[] = {'D', 'I', 'W', 'E'};
    char line[200];
    int n = snprintf(line, sizeof(line), "[thid] %c ", letters[(int)level]);
    int m = vsnprintf(line + n, sizeof(line) - n - 2, fmt, ap);
    if (m < 0) return;
    n += m;
    if (n > (int)sizeof(line) - 3) n = sizeof(line) - 3;
    line[n++] = '\r';
    line[n++] = '\n';
    out->write((const uint8_t*)line, (size_t)n);
  }

 private:
  Print* out_ = nullptr;
  LogLevel level_ = LogLevel::Info;
};

}  // namespace thid

/// The global logger: `THID_LOGGER.begin(Serial, thid::Logger::LogLevel::Debug);`
inline thid::Logger THID_LOGGER;
