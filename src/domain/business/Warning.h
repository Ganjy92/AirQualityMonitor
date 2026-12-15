#pragma once

#include <stdint.h>

namespace airmonitor::domain::business {

// Severity used by warnings and by the diagnostics API.
enum class Severity : uint8_t {
    Info = 0,
    Warning = 1,
    Error = 2,
};

inline const char* toString(Severity s) {
    switch (s) {
        case Severity::Warning: return "warning";
        case Severity::Error: return "error";
        default: return "info";
    }
}

// A human readable environmental warning. Strings must be string literals.
struct Warning {
    const char* code = "";
    Severity severity = Severity::Info;
    const char* message = "";
};

} // namespace airmonitor::domain::business
