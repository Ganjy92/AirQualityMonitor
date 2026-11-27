#include "LoggingService.h"

#include <Arduino.h>
#include <stdio.h>

namespace airmonitor {

namespace {
const char* levelTag(AppConfig::LogLevel level) {
    switch (level) {
        case AppConfig::LogLevel::Debug: return "DEBUG";
        case AppConfig::LogLevel::Info: return "INFO ";
        case AppConfig::LogLevel::Warning: return "WARN ";
        default: return "ERROR";
    }
}
} // namespace

void LoggingService::vlog(Level level, const char* fmt, va_list args) {
    if (fmt == nullptr || (uint8_t)level < (uint8_t)mLevel) {
        return;
    }
    char buffer[192];
    vsnprintf(buffer, sizeof(buffer), fmt, args);

    char prefix[24];
    snprintf(prefix, sizeof(prefix), "[%8lu][%s] ", (unsigned long)millis(), levelTag(level));
    Serial.print(prefix);
    Serial.println(buffer);
}

#define AIRMONITOR_LOG_IMPL(NAME, LEVEL)          \
    void LoggingService::NAME(const char* fmt, ...) { \
        va_list args;                             \
        va_start(args, fmt);                      \
        vlog(LEVEL, fmt, args);                   \
        va_end(args);                             \
    }

AIRMONITOR_LOG_IMPL(debug, Level::Debug)
AIRMONITOR_LOG_IMPL(info, Level::Info)
AIRMONITOR_LOG_IMPL(warn, Level::Warning)
AIRMONITOR_LOG_IMPL(error, Level::Error)

#undef AIRMONITOR_LOG_IMPL

} // namespace airmonitor
