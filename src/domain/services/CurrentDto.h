#pragma once

#include <stdint.h>

// domain::services: the API contract (DTOs).
//
// Plain structs, without dependencies on the business models or on the JSON
// library: they describe *what* each API exchanges. The server turns them into
// JSON, the business layer fills them in.
//
// Strings are `const char*` that point to data owned by the business layer:
// they are valid only for the duration of the call that produced the DTO.

namespace airmonitor::domain::services {

// Status of a value: "valid", "stale" or "invalid".
using StatusText = const char*;

// A single metric (raw or derived). GET /api/v1/current
struct MetricDto {
    const char* key = "";
    bool hasValue = false; // false -> value is null in the API
    float value = 0.0f;
    const char* unit = "";
    StatusText status = "invalid";
};

// An environmental warning.
struct WarningDto {
    const char* code = "";
    const char* severity = "info"; // "info", "warning", "error"
    const char* message = "";
};

// GET /api/v1/current
struct CurrentDto {
    static constexpr uint8_t kMaxMetrics = 20;
    static constexpr uint8_t kMaxWarnings = 8;

    uint32_t timestamp = 0; // Unix time (seconds)
    bool simulated = false;
    // Humidity the mold risk is based on: "room", "surfaceMeasured" or
    // "surfaceCalculated" (see AirQualityService).
    const char* moldRiskBasis = "room";
    // Inputs of the mold risk (moldRiskDetail in the API), when computed.
    struct MoldDetail {
        bool present = false;
        float humidity = 0.0f;         // % the risk is based on
        float threshold = 0.0f;        // % threshold for that humidity
        float hoursAbove = 0.0f;       // hours continuously at/above threshold
        float persistenceHours = 0.0f; // hours above threshold for "critical"
    } moldDetail;

    MetricDto metrics[kMaxMetrics];
    uint8_t metricCount = 0;

    WarningDto warnings[kMaxWarnings];
    uint8_t warningCount = 0;
};

} // namespace airmonitor::domain::services
