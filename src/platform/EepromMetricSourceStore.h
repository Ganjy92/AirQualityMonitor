#pragma once

#include "domain/business/RemoteMetricSources.h"

namespace airmonitor {
class LoggingService;
}

namespace airmonitor::platform {

// EepromMetricSourceStore: keeps the promoted remote sensors in their own
// EEPROM region (see EepromLayout.h), as JSON with magic, length and CRC32.
// Not touched by the credential reset: the promotions survive it.
class EepromMetricSourceStore : public domain::business::IMetricSourceStore {
  public:
    explicit EepromMetricSourceStore(LoggingService& log) : mLog(log) {}

    // Leaves `out` unchanged (no promotion) when nothing valid is stored.
    bool load(domain::business::RemoteMetricSources& out);
    bool save(const domain::business::RemoteMetricSources& sources) override;

  private:
    LoggingService& mLog;
};

} // namespace airmonitor::platform
