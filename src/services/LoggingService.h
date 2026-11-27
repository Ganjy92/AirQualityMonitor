#pragma once

#include <stdarg.h>
#include <stdint.h>

#include "AppConfig.h"

namespace airmonitor {

// LoggingService: centralizes serial log output and level filtering.
//
// Usage: gLog.info("Connected, IP %s", ip);   (printf-style)
class LoggingService {
  public:
    using Level = AppConfig::LogLevel;

    explicit LoggingService(Level minLevel = Level::Info) : mLevel(minLevel) {}

    void setLevel(Level level) { mLevel = level; }
    Level level() const { return mLevel; }

    void debug(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
    void info(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
    void warn(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
    void error(const char* fmt, ...) __attribute__((format(printf, 2, 3)));

  private:
    void vlog(Level level, const char* fmt, va_list args);

    Level mLevel;
};

} // namespace airmonitor
