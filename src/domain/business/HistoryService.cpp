#include "HistoryService.h"

#include <float.h>

namespace airmonitor::domain::business {

HistoryService::HistoryService(uint32_t capacity)
    : mCapacity((uint16_t)(capacity == 0 ? 1 : (capacity > kMaxCapacity ? kMaxCapacity : capacity))),
      mSize(0),
      mHead(0) {
    clear();
}

void HistoryService::push(const Sample& sample) {
    if (mSize < mCapacity) {
        mBuffer[(mHead + mSize) % mCapacity] = sample;
        ++mSize;
    } else {
        // Full: overwrite the oldest sample and advance the head.
        mBuffer[mHead] = sample;
        mHead = (uint16_t)((mHead + 1) % mCapacity);
    }
}

const Sample& HistoryService::at(uint16_t index) const {
    return mBuffer[(mHead + index) % mCapacity];
}

Statistics HistoryService::computeFrom(uint16_t first) const {
    Statistics stats;
    for (uint8_t m = 0; m < kMetricCount; ++m) {
        stats.min[m] = FLT_MAX;
        stats.max[m] = -FLT_MAX;
        stats.mean[m] = 0.0f;
        stats.count[m] = 0;
        stats.valid[m] = false;
    }

    for (uint16_t i = first; i < mSize; ++i) {
        const Sample& s = at(i);
        for (uint8_t m = 0; m < kMetricCount; ++m) {
            if (!s.isValid(m)) continue;
            const float v = s.values[m];
            if (v < stats.min[m]) stats.min[m] = v;
            if (v > stats.max[m]) stats.max[m] = v;
            stats.mean[m] += v;
            ++stats.count[m];
        }
    }

    for (uint8_t m = 0; m < kMetricCount; ++m) {
        if (stats.count[m] > 0) {
            stats.mean[m] /= (float)stats.count[m];
            stats.valid[m] = true;
        } else {
            stats.min[m] = 0.0f;
            stats.max[m] = 0.0f;
        }
    }
    return stats;
}

Statistics HistoryService::computeStatistics() const { return computeFrom(0); }

uint16_t HistoryService::firstIndexInWindow(uint32_t windowSeconds) const {
    if (mSize == 0) {
        return 0;
    }
    const uint32_t newest = at(mSize - 1).timestamp;
    const uint32_t cutoff = newest > windowSeconds ? newest - windowSeconds : 0;
    // Samples are chronological: find the first one at/after the cutoff.
    uint16_t i = 0;
    while (i < mSize && at(i).timestamp < cutoff) {
        ++i;
    }
    return i;
}

Statistics HistoryService::computeStatisticsForWindow(uint32_t windowSeconds) const {
    return computeFrom(firstIndexInWindow(windowSeconds));
}

void HistoryService::clear() {
    mSize = 0;
    mHead = 0;
    for (uint16_t i = 0; i < kMaxCapacity; ++i) {
        mBuffer[i] = Sample();
    }
    for (uint8_t m = 0; m < kMetricCount; ++m) {
        mSum[m] = 0.0f;
        mSumCount[m] = 0;
    }
}

void HistoryService::accumulate(const Measurements& meas) {
    for (uint8_t m = 0; m < kMetricCount; ++m) {
        if (meas[m].isValid() && mSumCount[m] < UINT16_MAX) {
            mSum[m] += meas[m].value;
            ++mSumCount[m];
        }
    }
}

bool HistoryService::commit(uint32_t timestamp) {
    Sample s;
    s.timestamp = timestamp;
    for (uint8_t m = 0; m < kMetricCount; ++m) {
        if (mSumCount[m] > 0) {
            s.set(m, mSum[m] / (float)mSumCount[m]);
        }
        mSum[m] = 0.0f;
        mSumCount[m] = 0;
    }
    if (s.validMask == 0) {
        return false;
    }
    push(s);
    return true;
}

} // namespace airmonitor::domain::business
