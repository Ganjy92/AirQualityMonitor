#include "SensorManager.h"

namespace airmonitor {

using namespace domain::business;

SensorManager::SensorManager(uint32_t defaultIntervalMs, uint8_t staleAfterIntervals)
    : mCount(0),
      mProvidedMask(0),
      mDefaultIntervalMs(defaultIntervalMs == 0 ? 5000 : defaultIntervalMs),
      mStaleAfterIntervals(staleAfterIntervals == 0 ? 1 : staleAfterIntervals),
      mOnError(nullptr) {}

bool SensorManager::add(ISensor* sensor) {
    if (sensor == nullptr || mCount >= kMaxSensors) {
        return false;
    }
    Slot& slot = mSlots[mCount++];
    slot = Slot();
    slot.sensor = sensor;
    slot.mask = metricMaskFromList(sensor->metrics());
    mProvidedMask |= slot.mask;
    return true;
}

uint32_t SensorManager::intervalOf(uint8_t index) const {
    if (index >= mCount) {
        return mDefaultIntervalMs;
    }
    uint32_t interval = mSlots[index].sensor->interval();
    return interval == 0 ? mDefaultIntervalMs : interval;
}

uint8_t SensorManager::poll(uint32_t nowMs) {
    uint8_t fresh = 0;
    for (uint8_t i = 0; i < mCount; ++i) {
        Slot& slot = mSlots[i];
        // Unsigned subtraction is safe across the millis() rollover.
        if (slot.attempted && (uint32_t)(nowMs - slot.lastAttemptMs) < intervalOf(i)) {
            continue;
        }
        slot.attempted = true;
        slot.lastAttemptMs = nowMs;

        if (slot.sensor->readOnce()) {
            slot.hasReading = true;
            slot.lastSuccessMs = nowMs;
            ++fresh;
        } else if (mOnError != nullptr) {
            const char* err = slot.sensor->lastError();
            mOnError(slot.sensor->name(), (err != nullptr && err[0]) ? err : "read failed");
        }
    }
    return fresh;
}

void SensorManager::collect(Measurements& out, uint32_t nowMs) const {
    out.reset();
    for (uint8_t i = 0; i < mCount; ++i) {
        const Slot& slot = mSlots[i];
        if (!slot.hasReading) {
            continue;
        }
        const uint32_t maxAge = intervalOf(i) * mStaleAfterIntervals;
        const bool stale = (uint32_t)(nowMs - slot.lastSuccessMs) > maxAge;
        slot.sensor->contribute(out, stale ? MetricStatus::Stale : MetricStatus::Valid);
    }
}

bool SensorManager::anySimulated() const {
    for (uint8_t i = 0; i < mCount; ++i) {
        if (mSlots[i].sensor->isSimulated()) {
            return true;
        }
    }
    return false;
}

uint32_t SensorManager::ageMs(uint8_t index, uint32_t nowMs) const {
    if (index >= mCount || !mSlots[index].hasReading) {
        return UINT32_MAX;
    }
    return (uint32_t)(nowMs - mSlots[index].lastSuccessMs);
}

} // namespace airmonitor
