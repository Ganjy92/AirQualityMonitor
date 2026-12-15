#pragma once

#include <stdint.h>

#include "ISensor.h"
#include "domain/business/Measurements.h"

namespace airmonitor {

// SensorManager: drives the acquisition of a set of sensors.
//
// It uses a non-blocking, millis()-based schedule so that each sensor is
// polled at its own interval without blocking the main loop. Errors are
// reported through the callback and never crash the firmware.
//
// Sensors are NOT owned: they must outlive the manager (use globals/statics).
class SensorManager {
  public:
    // Invoked when a sensor reports an error. Receives the sensor name and
    // the error message.
    using ErrorCallback = void (*)(const char* sensorName, const char* message);

    static constexpr uint8_t kMaxSensors = 8;

    explicit SensorManager(uint32_t defaultIntervalMs = 5000, uint8_t staleAfterIntervals = 3);

    SensorManager(const SensorManager&) = delete;
    SensorManager& operator=(const SensorManager&) = delete;

    // Register a sensor. Returns false if full or null.
    bool add(ISensor* sensor);

    void setErrorCallback(ErrorCallback cb) { mOnError = cb; }

    uint8_t count() const { return mCount; }
    ISensor* at(uint8_t index) const { return index < mCount ? mSlots[index].sensor : nullptr; }

    // Non-blocking acquisition step. `nowMs` is the current millis().
    // Returns the number of sensors that produced a fresh valid reading.
    uint8_t poll(uint32_t nowMs);

    // Merge the latest readings of all sensors into `out` (reset first).
    void collect(domain::business::Measurements& out, uint32_t nowMs) const;

    // Bitmask of the metrics provided by the registered sensors.
    uint16_t providedMask() const { return mProvidedMask; }

    // True when at least one registered sensor is simulated.
    bool anySimulated() const;

    // Milliseconds since the last valid reading of sensor `index`, or
    // UINT32_MAX if it never produced one.
    uint32_t ageMs(uint8_t index, uint32_t nowMs) const;

    uint32_t intervalOf(uint8_t index) const;

  private:
    struct Slot {
        ISensor* sensor = nullptr;
        uint16_t mask = 0;
        uint32_t lastAttemptMs = 0;
        uint32_t lastSuccessMs = 0;
        bool attempted = false;
        bool hasReading = false;
    };

    Slot mSlots[kMaxSensors];
    uint8_t mCount;
    uint16_t mProvidedMask;
    uint32_t mDefaultIntervalMs;
    uint8_t mStaleAfterIntervals;
    ErrorCallback mOnError;
};

} // namespace airmonitor
