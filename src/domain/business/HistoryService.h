#pragma once

#include <stdint.h>

#include "domain/business/Measurements.h"

namespace airmonitor::domain::business {

// A single stored sample: one value per metric plus a validity bitmask.
//
// The ring buffer stores compact structs, never JSON documents, to keep RAM
// usage predictable (48 bytes * 288 samples ~= 13.5 KB).
struct Sample {
    float values[kMetricCount] = {};
    uint32_t timestamp = 0;  // Unix epoch seconds (or uptime seconds before NTP sync)
    uint16_t validMask = 0;  // bit i set => values[i] is valid

    bool isValid(uint8_t metric) const { return (validMask >> metric) & 1u; }

    void set(uint8_t metric, float value) {
        values[metric] = value;
        validMask |= (uint16_t)(1u << metric);
    }
};

// Statistics aggregated over the stored samples.
struct Statistics {
    float min[kMetricCount];
    float max[kMetricCount];
    float mean[kMetricCount];
    uint32_t count[kMetricCount];
    bool valid[kMetricCount];
};

// HistoryService: a fixed-capacity ring buffer of aggregated samples plus
// statistics computation.
//
// Readings are averaged with accumulate() and stored once per period with
// commit(), so the buffer holds e.g. 24h at 5-minute resolution.
class HistoryService {
  public:
    static constexpr uint16_t kMaxCapacity = 288;

    // capacity: number of samples to retain (clamped to 1..kMaxCapacity).
    explicit HistoryService(uint32_t capacity);

    // Store a sample. The oldest sample is overwritten when full.
    void push(const Sample& sample);

    uint16_t size() const { return mSize; }
    uint16_t capacity() const { return mCapacity; }

    // Access a stored sample by chronological index (0 = oldest).
    const Sample& at(uint16_t index) const;

    // Most recent sample, or nullptr when empty.
    const Sample* latest() const { return mSize ? &at(mSize - 1) : nullptr; }

    // Statistics over all stored samples.
    Statistics computeStatistics() const;

    // Statistics over the samples not older than `windowSeconds` relative to
    // the newest sample.
    Statistics computeStatisticsForWindow(uint32_t windowSeconds) const;

    // Index of the first sample inside the window (for streaming).
    uint16_t firstIndexInWindow(uint32_t windowSeconds) const;

    void clear();

    // --- Aggregation -------------------------------------------------------
    // Add the Valid values of `m` to the running averages.
    void accumulate(const Measurements& m);

    // Push the averaged sample (if any value was accumulated) and reset the
    // accumulator. Returns true if a sample was stored.
    bool commit(uint32_t timestamp);

  private:
    Statistics computeFrom(uint16_t first) const;

    Sample mBuffer[kMaxCapacity];
    uint16_t mCapacity;
    uint16_t mSize;
    uint16_t mHead; // index of the oldest sample

    float mSum[kMetricCount];
    uint16_t mSumCount[kMetricCount];
};

} // namespace airmonitor::domain::business
