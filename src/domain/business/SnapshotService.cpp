#include "SnapshotService.h"

namespace airmonitor::domain::business {

SnapshotService::SnapshotService(SensorManager& sensors, AirQualityService& airQuality)
    : mSensors(sensors), mAirQuality(airQuality) {}

void SnapshotService::update(uint32_t nowMs) {
    mSensors.collect(mCurrent.raw, nowMs);
    mCurrent.derived = mAirQuality.compute(mCurrent.raw, nowMs);
    mCurrent.warningCount =
        mAirQuality.warnings(mCurrent.raw, mCurrent.derived, mCurrent.warnings, Snapshot::kMaxWarnings);
    mCurrent.updatedMs = nowMs == 0 ? 1 : nowMs;
}

} // namespace airmonitor::domain::business
