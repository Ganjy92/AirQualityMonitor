#pragma once

#include <stdint.h>

#include "DerivedMetrics.h"
#include "LogEntry.h"
#include "Measurements.h"

namespace airmonitor {

// Snapshot of everything exposed by /api/v1/current: raw measurements,
// derived metrics and warnings. Built by ApiLayer, read by the web server.
struct ApiInputs {
    static constexpr uint8_t kMaxWarnings = 8;

    Measurements raw;
    DerivedMetrics derived;

    Warning warnings[kMaxWarnings];
    uint8_t warningCount = 0;

    // millis() when the snapshot was built (0 = never).
    uint32_t updatedMs = 0;
};

} // namespace airmonitor
