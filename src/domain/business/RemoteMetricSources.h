#pragma once

#include <stdint.h>

#include "domain/business/Measurements.h"
#include "domain/business/RemoteSensorRegistry.h"

namespace airmonitor::domain::business {

// RemoteMetricSources: which remote device has been "promoted" to feed a
// local metric.
//
// Only the wall metrics can be promoted (surfaceTemperature,
// surfaceHumidity), and only from a device that sends a value tagged with
// that metric key. The promoted value then behaves like a local reading:
// it goes into the snapshot, the history and the derived metrics (mold and
// condensation risk).
//
// The binding is by device id: it survives restarts (saved through
// IMetricSourceStore) and holds even while the device is offline; meanwhile
// the metric is "invalid" or "stale".
//
// Pure C++ (no Arduino dependencies): unit tested on the host.
class RemoteMetricSources {
  public:
    static constexpr uint8_t kCount = 2;

    // Promotable metrics, in display order.
    static uint8_t metricAt(uint8_t index);
    static bool isPromotable(uint8_t metric) { return slotOf(metric) >= 0; }

    // Promoted device id for `metric`, "" when none.
    const char* deviceFor(uint8_t metric) const;
    bool isPromoted(uint8_t metric) const { return deviceFor(metric)[0] != '\0'; }

    // Returns false for a metric that is not promotable or an invalid id.
    bool set(uint8_t metric, const char* deviceId);
    void clear(uint8_t metric);

    // Writes the promoted values into `out` (overriding a local sensor):
    // valid or stale as the device, invalid when the device or its tagged
    // value is missing. Metrics without promotion are left untouched.
    void apply(const RemoteSensorRegistry& registry, Measurements& out, uint32_t nowMs) const;

  private:
    static int slotOf(uint8_t metric);

    char mDevice[kCount][RemoteSensorRegistry::kIdLen] = {};
};

// Persistence of the promotions (implemented by the platform, EEPROM).
class IMetricSourceStore {
  public:
    virtual ~IMetricSourceStore() = default;
    virtual bool save(const RemoteMetricSources& sources) = 0;
};

} // namespace airmonitor::domain::business
