#pragma once

#include <math.h>

#include "domain/business/MetricValue.h"

namespace airmonitor::domain::business {

// Derived metrics produced from raw sensor measurements.
//
// The indicators (comfort, ventilation, moldRisk, condensationRisk) all use
// the same scale: 0 = good, 1 = attention, 2 = bad.
// Which humidity the mold risk is based on, best first.
enum class MoldRiskBasis : uint8_t {
    Room,              // room air humidity (no wall data)
    SurfaceMeasured,   // humidity measured at the wall surface (promoted remote)
    SurfaceCalculated, // humidity at the wall from room air + wall temperature
};

inline const char* toString(MoldRiskBasis b) {
    switch (b) {
        case MoldRiskBasis::SurfaceMeasured: return "surfaceMeasured";
        case MoldRiskBasis::SurfaceCalculated: return "surfaceCalculated";
        default: return "room";
    }
}

struct DerivedMetrics {
    MetricValue dewPoint;                  // °C
    MetricValue absoluteHumidity;          // g/m³
    MetricValue calculatedSurfaceHumidity; // % at the wall, when not measured
    MetricValue comfort;                   // 0..2
    MetricValue ventilation;               // 0..2
    MetricValue moldRisk;                  // 0..2
    MetricValue condensationRisk;          // 0..2
    MoldRiskBasis moldRiskBasis = MoldRiskBasis::Room;
    // Inputs of the mold risk, shown on the dashboard (NAN = not computed).
    float moldHumidity = NAN;       // % the risk is based on (see basis)
    float moldThreshold = NAN;      // % threshold for that humidity
    float moldHoursAbove = 0.0f;    // hours continuously at/above threshold
};

// Pure, hardware independent formulas (unit tested on the host).
namespace metrics {

inline bool inRange(float t, float rh) {
    return t >= -40.0f && t <= 85.0f && rh > 0.0f && rh <= 100.0f;
}

// Dew point (°C) with the Magnus formula. NaN for out-of-range inputs.
inline float dewPointC(float tempC, float rhPercent) {
    if (!inRange(tempC, rhPercent)) {
        return NAN;
    }
    const float a = 17.62f;
    const float b = 243.12f;
    const float gamma = logf(rhPercent / 100.0f) + (a * tempC) / (b + tempC);
    return (b * gamma) / (a - gamma);
}

// Absolute humidity (g/m³). NaN for out-of-range inputs.
inline float absoluteHumidityGpm3(float tempC, float rhPercent) {
    if (!inRange(tempC, rhPercent)) {
        return NAN;
    }
    const float saturationHpa = 6.112f * expf((17.67f * tempC) / (tempC + 243.5f));
    return (saturationHpa * rhPercent * 2.1674f) / (273.15f + tempC);
}

// Relative humidity (%) of the room air once cooled to the wall surface
// temperature: the same water vapour, a lower saturation pressure (Magnus).
// Capped at 100 (beyond that the vapour condenses). NaN for invalid inputs.
inline float surfaceRelativeHumidity(float airTempC, float airRhPercent, float surfaceTempC) {
    if (!inRange(airTempC, airRhPercent) || surfaceTempC < -40.0f || surfaceTempC > 85.0f) {
        return NAN;
    }
    auto saturationHpa = [](float t) { return 6.112f * expf((17.62f * t) / (243.12f + t)); };
    const float rh = airRhPercent * saturationHpa(airTempC) / saturationHpa(surfaceTempC);
    return rh > 100.0f ? 100.0f : rh;
}

// 0 = inside [low, high], 1 = within `tolerance` outside of it, 2 = beyond.
inline int comfortIndicator(float tempC, float low, float high, float tolerance = 2.0f) {
    if (tempC >= low && tempC <= high) return 0;
    if (tempC >= low - tolerance && tempC <= high + tolerance) return 1;
    return 2;
}

// 0 = below `good`, 1 = between good and poor, 2 = at/above `poor`.
inline int ventilationIndicator(float co2Ppm, float good, float poor) {
    if (co2Ppm < good) return 0;
    if (co2Ppm < poor) return 1;
    return 2;
}

// 0 = humidity below threshold, 1 = above threshold but not for long,
// 2 = above threshold for at least `persistenceHours`.
inline int moldRisk(float rhPercent, float thresholdRh, float hoursAbove, float persistenceHours) {
    if (rhPercent < thresholdRh) return 0;
    return hoursAbove >= persistenceHours ? 2 : 1;
}

// 2 = surface at/below dew point (condensation), 1 = within `margin` °C,
// 0 = safe.
inline int condensationRisk(float dewPointC, float surfaceTemperatureC, float margin) {
    if (surfaceTemperatureC <= dewPointC) return 2;
    if (surfaceTemperatureC - dewPointC < margin) return 1;
    return 0;
}

} // namespace metrics
} // namespace airmonitor::domain::business
