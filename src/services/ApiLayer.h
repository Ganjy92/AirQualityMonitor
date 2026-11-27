#pragma once

#include <stdint.h>

#include "ApiInputs.h"
#include "sensors/SensorManager.h"
#include "services/AirQualityService.h"

namespace airmonitor {

// ApiLayer: assembles the ApiInputs snapshot (raw + derived + warnings) from
// the sensors and the AirQualityService. This is the single place that maps
// sensor readings to the API response shape.
class ApiLayer {
  public:
    ApiLayer(SensorManager& sensors, AirQualityService& airQuality);

    // Rebuild the snapshot from the latest sensor readings.
    void update(uint32_t nowMs);

    const ApiInputs& current() const { return mCurrent; }

  private:
    SensorManager& mSensors;
    AirQualityService& mAirQuality;
    ApiInputs mCurrent;
};

} // namespace airmonitor
