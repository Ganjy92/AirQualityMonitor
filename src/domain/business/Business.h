#pragma once

#include "AppConfig.h"
#include "domain/business/HistoryService.h"
#include "domain/business/IBusiness.h"
#include "domain/business/IPlatform.h"
#include "domain/business/RemoteMetricSources.h"
#include "domain/business/RemoteSensorRegistry.h"
#include "domain/business/SnapshotService.h"
#include "sensors/SensorManager.h"

namespace airmonitor::domain::business {

// Business: implements IBusiness on top of the business services
// (snapshot, history, remote registry and promotions) and maps the business models to the
// DTOs of domain::services.
//
// Pure C++ (no Arduino): hardware data comes through IPlatform.
class Business : public IBusiness {
  public:
    Business(const AppConfig& config, SensorManager& sensors, SnapshotService& snapshot,
             HistoryService& history, RemoteSensorRegistry& remote, RemoteMetricSources& sources,
             IMetricSourceStore& sourceStore, IPlatform& platform);

    services::CurrentDto getCurrent() override;
    void getHistory(uint32_t hours, services::IHistoryWriter& writer) override;
    services::StatisticsDto getStatistics(uint32_t hours) override;
    void getSensors(const SensorVisitor& visit) override;
    services::StatusDto getStatus() override;
    services::ConfigDto getConfig() override;
    void getRemote(const RemoteDeviceVisitor& visit) override;
    services::RemotePostResultDto postRemote(const services::RemotePostRequestDto& request) override;
    void getPromotions(const PromotionVisitor& visit) override;
    services::PromotionResultDto promote(const services::PromotionRequestDto& request) override;
    services::PromotionResultDto demote(const char* metric) override;

  private:
    // 0 or more than the stored history -> whole history.
    uint32_t clampHours(uint32_t hours) const;

    const AppConfig& mConfig;
    SensorManager& mSensors;
    SnapshotService& mSnapshot;
    HistoryService& mHistory;
    RemoteSensorRegistry& mRemote;
    RemoteMetricSources& mSources;
    IMetricSourceStore& mSourceStore;
    IPlatform& mPlatform;
};

} // namespace airmonitor::domain::business
