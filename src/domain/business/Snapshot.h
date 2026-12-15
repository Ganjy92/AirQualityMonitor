#pragma once

#include <stdint.h>

#include "domain/business/DerivedMetrics.h"
#include "domain/business/Warning.h"
#include "domain/business/Measurements.h"

namespace airmonitor::domain::business {

// Snapshot: the latest business state of the local sensors (raw
// measurements, derived metrics, warnings). Built by SnapshotService, mapped
// to CurrentDto by Business.
struct Snapshot {
    static constexpr uint8_t kMaxWarnings = 8;

    Measurements raw;
    DerivedMetrics derived;

    Warning warnings[kMaxWarnings];
    uint8_t warningCount = 0;

    // millis() when the snapshot was built (0 = never).
    uint32_t updatedMs = 0;
};

} // namespace airmonitor::domain::business
