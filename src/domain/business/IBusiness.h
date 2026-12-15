#pragma once

#include <stdint.h>

#include <functional>

#include "domain/services/ConfigDto.h"
#include "domain/services/CurrentDto.h"
#include "domain/services/HistoryDto.h"
#include "domain/services/RemoteDto.h"
#include "domain/services/SensorDto.h"
#include "domain/services/StatisticsDto.h"
#include "domain/services/StatusDto.h"

namespace airmonitor::domain::business {

// IBusiness: the operations behind the REST API, one method per endpoint.
//
// Takes and returns only DTOs (domain::services), so whoever exposes it
// (today the HTTP server) knows nothing about the business models, and the
// business layer knows nothing about HTTP or JSON.
class IBusiness {
  public:
    using SensorVisitor = std::function<void(const services::SensorDto&)>;
    using RemoteDeviceVisitor = std::function<void(const services::RemoteDeviceDto&)>;

    virtual ~IBusiness() = default;

    // GET /api/v1/current: raw + derived metrics and active warnings.
    virtual services::CurrentDto getCurrent() = 0;

    // GET /api/v1/history?hours=N: samples of the last N hours (0 or out of
    // range = whole history), pushed to `writer` one by one.
    virtual void getHistory(uint32_t hours, services::IHistoryWriter& writer) = 0;

    // GET /api/v1/statistics?hours=N: min/max/mean per metric.
    virtual services::StatisticsDto getStatistics(uint32_t hours) = 0;

    // GET /api/v1/sensors: local sensors first, then remote devices.
    virtual void getSensors(const SensorVisitor& visit) = 0;

    // GET /api/v1/status: device diagnostics.
    virtual services::StatusDto getStatus() = 0;

    // GET /api/v1/config: public configuration.
    virtual services::ConfigDto getConfig() = 0;

    // GET /api/v1/remote: latest values of every remote device.
    virtual void getRemote(const RemoteDeviceVisitor& visit) = 0;

    // POST /api/v1/remote: store the values pushed by a remote device.
    virtual services::RemotePostResultDto postRemote(const services::RemotePostRequestDto& request) = 0;
};

} // namespace airmonitor::domain::business
