#pragma once

#include <stdint.h>

#include "domain/business/Measurements.h"
#include "domain/business/MetricValue.h"

namespace airmonitor::domain::business {

// RemoteSensorRegistry: latest values pushed by remote devices on the local
// network (POST /api/v1/remote).
//
// Remote values are generic (name, value, unit): they are shown on the
// dashboard as they are. A value may carry a tag (a metric key, e.g.
// "surfaceTemperature"): a tagged value of a promoted device feeds that
// metric, its history and the derived metrics (see RemoteMetricSources).
//
// Each update replaces the whole value set of a device. A device whose last
// update is older than `staleAfterIntervals` x its interval is "stale"; after
// a longer time it is removed to free the slot.
//
// Pure C++ (no Arduino dependencies): unit tested on the host.
class RemoteSensorRegistry {
  public:
    static constexpr uint8_t kMaxDevices = 8;
    static constexpr uint8_t kMaxReadings = 8;
    static constexpr uint8_t kIdLen = 24;   // incl. terminator -> max 23 chars
    static constexpr uint8_t kNameLen = 24; // max 23 bytes (UTF-8)
    static constexpr uint8_t kUnitLen = 12; // max 11 bytes (UTF-8)

    static constexpr uint32_t kDefaultIntervalMs = 60000;
    static constexpr uint32_t kMinIntervalMs = 1000;
    static constexpr uint32_t kMaxIntervalMs = 3600000;
    // Devices silent for longer than max(kMinExpireMs, 2 x stale window)
    // are removed.
    static constexpr uint32_t kMinExpireMs = 3600000;

    static constexpr uint8_t kNoTag = kMetricCount;

    struct Reading {
        char name[kNameLen];
        char unit[kUnitLen];
        float value;
        uint8_t tag = kNoTag; // MetricId the value stands for, kNoTag = none
    };

    struct Device {
        bool used = false;
        char id[kIdLen] = {0};
        Reading readings[kMaxReadings];
        uint8_t count = 0;
        uint32_t intervalMs = kDefaultIntervalMs;
        uint32_t lastUpdateMs = 0;
        uint32_t updates = 0;
    };

    enum class UpdateResult : uint8_t { Ok, Full, Invalid };

    explicit RemoteSensorRegistry(uint8_t staleAfterIntervals = 3);

    // Validation helpers (used by the HTTP layer before calling update()).
    // Device id: 1..23 chars of [A-Za-z0-9._-].
    static bool isValidId(const char* id);
    // Name: 1..23 bytes, unit: 0..11 bytes; no control characters.
    static bool isValidName(const char* name);
    static bool isValidUnit(const char* unit);

    // Store a full snapshot for `id`. `count` must be 1..kMaxReadings and
    // every string valid. intervalMs = 0 -> default; clamped to the limits.
    UpdateResult update(const char* id, const Reading* readings, uint8_t count, uint32_t intervalMs,
                        uint32_t nowMs);

    // Remove devices silent for too long.
    void purge(uint32_t nowMs);

    uint8_t deviceCount() const;
    // i-th used device (0..deviceCount()-1), or nullptr.
    const Device* deviceAt(uint8_t i) const;

    // Device by id, or nullptr.
    const Device* findDevice(const char* id) const;

    // The value of `d` tagged `tag`, or nullptr (at most one per tag).
    static const Reading* taggedReading(const Device& d, uint8_t tag);

    MetricStatus statusOf(const Device& d, uint32_t nowMs) const;
    uint32_t ageMs(const Device& d, uint32_t nowMs) const { return nowMs - d.lastUpdateMs; }

  private:
    uint32_t staleWindowMs(const Device& d) const { return d.intervalMs * mStaleAfterIntervals; }
    uint32_t expireMs(const Device& d) const;
    int find(const char* id) const;

    Device mDevices[kMaxDevices];
    uint8_t mStaleAfterIntervals;
};

} // namespace airmonitor::domain::business
