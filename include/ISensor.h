#pragma once

#include <stdint.h>

#include "domain/business/Measurements.h"
#include "domain/business/MetricValue.h"

namespace airmonitor {

// ISensor: the common interface every sensor driver implements.
//
// Implementing this interface lets new sensors be added without touching the
// application logic: the SensorManager only depends on this abstraction.
//
// Sensors must never block for long. readOnce() should return quickly and
// report errors through lastError() instead of failing silently.
class ISensor {
  public:
    virtual ~ISensor() = default;

    virtual const char* name() const = 0;

    // Called once during setup. Returns true on success.
    virtual bool initialize() = 0;

    // Perform a single non-blocking acquisition attempt.
    // Returns true if a valid reading was produced, false otherwise.
    virtual bool readOnce() = 0;

    // Comma separated list of the metric keys this sensor produces
    // (see metricInfo() in Measurements.h), e.g. "temperature,humidity".
    virtual const char* metrics() const = 0;

    // Write the last valid reading into `out`, tagging each value with
    // `status` (Valid or Stale, decided by the SensorManager).
    virtual void contribute(domain::business::Measurements& out, domain::business::MetricStatus status) const = 0;

    // Current operational state.
    virtual domain::business::MetricStatus status() const = 0;

    // The most recent error message, or "" if none.
    virtual const char* lastError() const = 0;

    // Recommended sampling interval in milliseconds (0 = manager default).
    virtual uint32_t interval() const = 0;

    // True for simulated sensors (reported by the API).
    virtual bool isSimulated() const { return false; }
};

} // namespace airmonitor
