#pragma once

#include <stdint.h>

namespace airmonitor::domain::services {

// GET /api/v1/config: public configuration (no secrets).
struct ConfigDto {
    struct Thresholds {
        float highHumidity = 0.0f;
        float veryHighHumidity = 0.0f;
        float lowHumidity = 0.0f;
        float comfortLow = 0.0f;
        float comfortHigh = 0.0f;
        float moldHumidity = 0.0f;
        float moldSurfaceHumidity = 0.0f;
        float moldPersistenceHours = 0.0f;
        float condensationMargin = 0.0f;
        float ventilationGood = 0.0f;
        float ventilationPoor = 0.0f;
        float pm25High = 0.0f;
    };

    const char* deviceName = "";
    const char* hostname = "";
    const char* firmwareVersion = "";
    uint32_t dashboardRefreshMs = 0;
    uint32_t defaultSamplingMs = 0;
    uint32_t historyHours = 0;
    uint32_t historyResolutionMinutes = 0;
    bool simulated = false;
    Thresholds thresholds;
};

} // namespace airmonitor::domain::services
