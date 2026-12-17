#pragma once

#include <stdint.h>

namespace airmonitor::domain::services {

// GET /api/v1/history: response header.
struct HistoryInfoDto {
    uint32_t hours = 0;
    uint32_t resolutionMinutes = 0;
};

// One averaged history sample. Only the metrics with a value are listed.
struct HistorySampleDto {
    static constexpr uint8_t kMaxValues = 12;

    struct Value {
        const char* key = "";
        float value = 0.0f;
    };

    uint32_t timestamp = 0; // Unix time, or uptime seconds before NTP sync
    Value values[kMaxValues];
    uint8_t count = 0;
};

// The history can hold hundreds of samples: they are not returned as an
// array (too much RAM on the ESP8266) but pushed one by one to a writer,
// so the server can stream the response.
class IHistoryWriter {
  public:
    virtual ~IHistoryWriter() = default;

    // Called once, before the samples.
    virtual void begin(const HistoryInfoDto& info) = 0;
    // Called for every sample, oldest first.
    virtual void sample(const HistorySampleDto& sample) = 0;
    // Called once, after the last sample.
    virtual void end() = 0;
};

} // namespace airmonitor::domain::services
