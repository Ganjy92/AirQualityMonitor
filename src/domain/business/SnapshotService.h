#pragma once

#include <stdint.h>

#include "domain/business/Snapshot.h"
#include "sensors/SensorManager.h"
#include "domain/business/AirQualityService.h"
#include "domain/business/RemoteMetricSources.h"
#include "domain/business/RemoteSensorRegistry.h"

namespace airmonitor::domain::business {

// SnapshotService: rebuilds the Snapshot (raw + derived + warnings) from the
// local sensors, the promoted remote values and the AirQualityService.
class SnapshotService {
  public:
    SnapshotService(SensorManager& sensors, AirQualityService& airQuality, const RemoteSensorRegistry& remote,
                    const RemoteMetricSources& sources);

    // Rebuild the snapshot from the latest sensor readings.
    void update(uint32_t nowMs);

    const Snapshot& current() const { return mCurrent; }

  private:
    SensorManager& mSensors;
    AirQualityService& mAirQuality;
    const RemoteSensorRegistry& mRemote;
    const RemoteMetricSources& mSources;
    Snapshot mCurrent;
};

} // namespace airmonitor::domain::business
