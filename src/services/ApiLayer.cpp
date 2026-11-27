#include "ApiLayer.h"

namespace airmonitor {

ApiLayer::ApiLayer(SensorManager& sensors, AirQualityService& airQuality)
    : mSensors(sensors), mAirQuality(airQuality) {}

void ApiLayer::update(uint32_t nowMs) {
    mSensors.collect(mCurrent.raw, nowMs);
    mCurrent.derived = mAirQuality.compute(mCurrent.raw, nowMs);
    mCurrent.warningCount =
        mAirQuality.warnings(mCurrent.raw, mCurrent.derived, mCurrent.warnings, ApiInputs::kMaxWarnings);
    mCurrent.updatedMs = nowMs == 0 ? 1 : nowMs;
}

} // namespace airmonitor
