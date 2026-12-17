#pragma once

#include <stdint.h>
#include <string.h>

#include "domain/business/MetricValue.h"

namespace airmonitor::domain::business {

// Identifiers of the raw metrics. The order is also the storage order used by
// the history ring buffer, so append new metrics before kMetricCount.
//
// The JSON keys are also the tags a remote sensor can put on its values
// (POST /api/v1/remote, "tag"): a tagged value can be promoted to feed the
// metric with that key (see RemoteMetricSources).
enum MetricId : uint8_t {
    kTemperature = 0, // °C
    kHumidity,        // % RH
    kPressure,        // hPa
    kCo2,             // measured CO2 (ppm)
    kTvoc,            // TVOC (ppb)
    kEco2,            // estimated CO2 (ppm)
    kPm25,            // PM2.5 (µg/m³)
    kIlluminance,     // lux
    kMq135,           // relative contamination index (0..100)
    kSurfaceTemperature, // wall surface temperature (°C), local or promoted remote
    kSurfaceHumidity,    // relative humidity at the wall surface (%), promoted remote
    kMetricCount
};

// Static description of a metric: JSON key and unit.
struct MetricInfo {
    const char* key;
    const char* unit;
};

inline const MetricInfo& metricInfo(uint8_t id) {
    static const MetricInfo kInfo[kMetricCount + 1] = {
        {"temperature", unit::Celsius()},
        {"humidity", unit::Percent()},
        {"pressure", unit::Hpa()},
        {"co2", unit::Ppm()},
        {"tvoc", unit::Ppb()},
        {"eco2", unit::Ppm()},
        {"pm25", unit::Ugm3()},
        {"illuminance", unit::Lux()},
        {"mq135", unit::None()},
        {"surfaceTemperature", unit::Celsius()},
        {"surfaceHumidity", unit::Percent()},
        {"", ""}, // sentinel for out-of-range ids
    };
    return kInfo[id < kMetricCount ? id : kMetricCount];
}

// Returns the MetricId for a JSON key, or kMetricCount if unknown.
inline uint8_t metricIdFromKey(const char* key, size_t len) {
    if (key == nullptr) return kMetricCount;
    for (uint8_t i = 0; i < kMetricCount; ++i) {
        const char* k = metricInfo(i).key;
        if (strlen(k) == len && strncmp(k, key, len) == 0) {
            return i;
        }
    }
    return kMetricCount;
}

// Bitmask of the metrics listed in a comma separated string,
// e.g. "temperature,humidity" -> (1 << kTemperature) | (1 << kHumidity).
inline uint16_t metricMaskFromList(const char* list) {
    uint16_t mask = 0;
    if (list == nullptr) {
        return mask;
    }
    const char* p = list;
    while (*p) {
        while (*p == ' ' || *p == ',') ++p;
        const char* start = p;
        while (*p && *p != ',' && *p != ' ') ++p;
        if (p > start) {
            uint8_t id = metricIdFromKey(start, (size_t)(p - start));
            if (id < kMetricCount) {
                mask |= (uint16_t)(1u << id);
            }
        }
    }
    return mask;
}

// The full set of raw measurements, indexed by MetricId.
// Metrics nobody provides stay Invalid, so consumers must check status.
struct Measurements {
    MetricValue values[kMetricCount];

    Measurements() { reset(); }

    void reset() {
        for (uint8_t i = 0; i < kMetricCount; ++i) {
            values[i] = MetricValue();
            values[i].unit = metricInfo(i).unit;
        }
    }

    MetricValue& operator[](uint8_t id) { return values[id]; }
    const MetricValue& operator[](uint8_t id) const { return values[id]; }
};

} // namespace airmonitor::domain::business
