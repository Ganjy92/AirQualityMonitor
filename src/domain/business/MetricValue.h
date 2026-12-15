#pragma once

#include <stdint.h>

namespace airmonitor::domain::business {

// Quality / validity of a measurement.
enum class MetricStatus : uint8_t {
    Invalid = 0, // no reading, sensor error or value out of range
    Valid = 1,   // last reading accepted and fresh
    Stale = 2,   // last reading is too old to be trusted
};

inline const char* toString(MetricStatus s) {
    switch (s) {
        case MetricStatus::Valid: return "valid";
        case MetricStatus::Stale: return "stale";
        default: return "invalid";
    }
}

// Canonical unit strings used across the API and the dashboard.
namespace unit {
constexpr const char* Celsius() { return "°C"; }
constexpr const char* Percent() { return "%"; }
constexpr const char* Hpa() { return "hPa"; }
constexpr const char* Gpm3() { return "g/m³"; }
constexpr const char* Ppm() { return "ppm"; }
constexpr const char* Ppb() { return "ppb"; }
constexpr const char* Ugm3() { return "µg/m³"; }
constexpr const char* Lux() { return "lux"; }
constexpr const char* None() { return ""; }
} // namespace unit

// A single scalar measurement value.
struct MetricValue {
    float value = 0.0f;
    const char* unit = "";
    MetricStatus status = MetricStatus::Invalid;

    bool isValid() const { return status == MetricStatus::Valid; }
    bool isInvalid() const { return status == MetricStatus::Invalid; }

    void set(float v, MetricStatus s) {
        value = v;
        status = s;
    }
};

} // namespace airmonitor::domain::business
