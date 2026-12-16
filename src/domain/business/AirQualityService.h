#pragma once

#include <stdint.h>

#include "AppConfig.h"
#include "domain/business/DerivedMetrics.h"
#include "domain/business/Warning.h"
#include "domain/business/Measurements.h"

namespace airmonitor::domain::business {

// AirQualityService: computes derived environmental metrics from raw sensor
// measurements and produces human-readable warnings.
//
// Pure logic over Measurements, so it can be unit-tested without hardware.
class AirQualityService {
  public:
    explicit AirQualityService(const AppConfig::Thresholds& thresholds);

    // Compute all derived metrics. `nowMs` (millis()) is used to track how
    // long the humidity has stayed above the mold threshold.
    DerivedMetrics compute(const Measurements& in, uint32_t nowMs);

    // Fill `out` with up to `maxCount` warnings. Returns how many were written.
    uint8_t warnings(const Measurements& in, const DerivedMetrics& derived, Warning* out,
                     uint8_t maxCount) const;

    // Hours the humidity has been continuously above the mold threshold.
    float hoursAboveMoldThreshold() const { return mHoursAbove; }

  private:
    const AppConfig::Thresholds& mTh;
    MoldRiskBasis mBasis = MoldRiskBasis::Room; // basis of the running mold timer
    bool mHumid;
    uint32_t mHumidSinceMs;
    float mHoursAbove;
};

} // namespace airmonitor::domain::business
