#pragma once

#include <stdint.h>

namespace airmonitor::domain::services {

// GET /api/v1/sensors: one local or remote sensor.
//
// The list is pushed item by item (see IBusiness::getSensors), so the strings
// only need to live for the duration of the callback.
struct SensorDto {
    const char* name = "";
    const char* metrics = "";   // comma separated metric names
    const char* status = "invalid";
    const char* lastError = "";
    uint32_t intervalMs = 0;
    bool hasLastRead = false;   // false -> lastReadAgeMs is null in the API
    uint32_t lastReadAgeMs = 0;
    bool simulated = false;
    bool remote = false;        // true = values pushed via POST /api/v1/remote
};

} // namespace airmonitor::domain::services
