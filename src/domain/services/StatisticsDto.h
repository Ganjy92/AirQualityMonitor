#pragma once

#include <stdint.h>

namespace airmonitor::domain::services {

// GET /api/v1/statistics
struct StatisticsDto {
    static constexpr uint8_t kMaxEntries = 12;

    struct Entry {
        const char* key = "";
        float min = 0.0f;
        float max = 0.0f;
        float mean = 0.0f;
        uint32_t count = 0;
    };

    uint32_t hours = 0;
    Entry entries[kMaxEntries]; // only metrics with at least one sample
    uint8_t count = 0;
};

} // namespace airmonitor::domain::services
