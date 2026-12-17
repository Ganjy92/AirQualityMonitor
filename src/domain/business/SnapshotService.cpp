#include "SnapshotService.h"

namespace airmonitor::domain::business {

SnapshotService::SnapshotService(SensorManager& sensors, AirQualityService& airQuality,
                                 const RemoteSensorRegistry& remote, const RemoteMetricSources& sources)
    : mSensors(sensors), mAirQuality(airQuality), mRemote(remote), mSources(sources) {}

void SnapshotService::update(uint32_t nowMs) {
    mSensors.collect(mCurrent.raw, nowMs);
    mSources.apply(mRemote, mCurrent.raw, nowMs);
    mCurrent.derived = mAirQuality.compute(mCurrent.raw, nowMs);
    mCurrent.warningCount =
        mAirQuality.warnings(mCurrent.raw, mCurrent.derived, mCurrent.warnings, Snapshot::kMaxWarnings);
    mCurrent.updatedMs = nowMs == 0 ? 1 : nowMs;
}

} // namespace airmonitor::domain::business
