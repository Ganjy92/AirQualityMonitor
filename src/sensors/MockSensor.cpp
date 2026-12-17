#include "MockSensor.h"

#include <math.h>

namespace airmonitor {

using namespace domain::business;

MockSensor::MockSensor(const char* name, const char* metrics, uint32_t intervalMs,
                       float temperatureBase, float humidityBase, float pressureBase)
    : mName(name),
      mMetrics(metrics),
      mMask(metricMaskFromList(metrics)),
      mInterval(intervalMs),
      mInitialized(false),
      mStatus(MetricStatus::Invalid),
      mLastError(""),
      mTemperatureBase(temperatureBase),
      mHumidityBase(humidityBase),
      mPressureBase(pressureBase),
      mPhase(0.0f),
      mReadCount(0) {
    for (uint8_t i = 0; i < kMetricCount; ++i) {
        mValues[i] = 0.0f;
    }
}

bool MockSensor::initialize() {
    if (mMask == 0) {
        mLastError = "no known metrics in list";
        mStatus = MetricStatus::Invalid;
        return false;
    }
    mInitialized = true;
    mLastError = "";
    return true;
}

bool MockSensor::readOnce() {
    if (!mInitialized) {
        mLastError = "not initialized";
        mStatus = MetricStatus::Invalid;
        return false;
    }

    // Advance the simulated clock so values drift over time.
    mPhase += 0.05f;
    const float t = mPhase;
    auto wave = [](float x) { return 0.5f + 0.5f * sinf(x); }; // 0..1

    mValues[kTemperature] = mTemperatureBase + 3.0f * sinf(t * 0.3f);
    mValues[kHumidity] = mHumidityBase + 15.0f * sinf(t * 0.2f);
    mValues[kPressure] = mPressureBase + 2.0f * sinf(t * 0.1f);
    mValues[kCo2] = 450.0f + 700.0f * wave(t * 0.15f);
    mValues[kTvoc] = 50.0f + 250.0f * wave(t * 0.25f);
    mValues[kEco2] = 420.0f + 600.0f * wave(t * 0.17f);
    mValues[kPm25] = 3.0f + 30.0f * wave(t * 0.35f);
    mValues[kIlluminance] = 50.0f + 700.0f * wave(t * 0.1f);
    mValues[kMq135] = 10.0f + 40.0f * wave(t * 0.2f);
    // Cold wall: a few degrees below the air temperature.
    mValues[kSurfaceTemperature] = mValues[kTemperature] - 8.0f + 3.0f * sinf(t * 0.05f);
    mValues[kSurfaceHumidity] = mValues[kHumidity] + 15.0f + 5.0f * sinf(t * 0.07f);
    if (mValues[kSurfaceHumidity] > 100.0f) mValues[kSurfaceHumidity] = 100.0f;

    mStatus = MetricStatus::Valid;
    mLastError = "";
    ++mReadCount;
    return true;
}

void MockSensor::contribute(Measurements& out, MetricStatus status) const {
    for (uint8_t i = 0; i < kMetricCount; ++i) {
        if (mMask & (1u << i)) {
            out[i].set(mValues[i], status);
        }
    }
}

} // namespace airmonitor
