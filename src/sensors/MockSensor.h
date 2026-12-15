#pragma once

#include "ISensor.h"

namespace airmonitor {

// MockSensor: a sensor that produces clearly-labeled simulated data.
//
// It lets the whole system (web server, history, dashboard) be developed
// without physical hardware. Values drift slowly around a base point so the
// dashboard looks alive, and the API flags them as simulated.
//
// Only the metrics requested at construction are produced, so the mock can
// emulate a real sensor (e.g. a BME280: "temperature,humidity,pressure").
class MockSensor : public ISensor {
  public:
    MockSensor(const char* name, const char* metrics, uint32_t intervalMs = 2000,
               float temperatureBase = 21.0f, float humidityBase = 55.0f,
               float pressureBase = 1013.0f);

    const char* name() const override { return mName; }
    bool initialize() override;
    bool readOnce() override;
    const char* metrics() const override { return mMetrics; }
    void contribute(domain::business::Measurements& out, domain::business::MetricStatus status) const override;
    domain::business::MetricStatus status() const override { return mStatus; }
    const char* lastError() const override { return mLastError; }
    uint32_t interval() const override { return mInterval; }
    bool isSimulated() const override { return true; }

    uint32_t readCount() const { return mReadCount; }

  private:
    const char* mName;
    const char* mMetrics;
    uint16_t mMask;
    uint32_t mInterval;
    bool mInitialized;
    domain::business::MetricStatus mStatus;
    const char* mLastError;

    float mTemperatureBase;
    float mHumidityBase;
    float mPressureBase;

    float mPhase;
    float mValues[domain::business::kMetricCount];
    uint32_t mReadCount;
};

} // namespace airmonitor
