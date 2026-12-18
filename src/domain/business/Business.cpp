#include "Business.h"

#include <math.h>
#include <string.h>

namespace airmonitor::domain::business {

namespace {

static_assert(services::HistorySampleDto::kMaxValues >= kMetricCount, "HistorySampleDto too small");
static_assert(services::StatisticsDto::kMaxEntries >= kMetricCount, "StatisticsDto too small");
static_assert(services::CurrentDto::kMaxMetrics >= kMetricCount + 7, "CurrentDto too small");
static_assert(services::CurrentDto::kMaxWarnings >= Snapshot::kMaxWarnings, "CurrentDto too small");
static_assert(services::RemotePostRequestDto::kMaxSensors == RemoteSensorRegistry::kMaxReadings,
              "remote limits differ");

void addMetric(services::CurrentDto& dto, const char* key, const MetricValue& v) {
    if (dto.metricCount >= services::CurrentDto::kMaxMetrics) return;
    services::MetricDto& m = dto.metrics[dto.metricCount++];
    m.key = key;
    m.hasValue = !v.isInvalid();
    m.value = v.value;
    m.unit = v.unit;
    m.status = toString(v.status);
}

services::RemotePostResultDto invalid(const char* error) {
    services::RemotePostResultDto r;
    r.status = services::RemotePostStatus::Invalid;
    r.error = error;
    return r;
}

services::PromotionResultDto promotionResult(services::PromotionStatus status, const char* error = "") {
    services::PromotionResultDto r;
    r.status = status;
    r.error = error;
    return r;
}

// Metric id of a promotable metric key, or kMetricCount.
uint8_t promotableMetric(const char* key) {
    const uint8_t m = key ? metricIdFromKey(key, strlen(key)) : kMetricCount;
    return RemoteMetricSources::isPromotable(m) ? m : kMetricCount;
}

} // namespace

Business::Business(const AppConfig& config, SensorManager& sensors, SnapshotService& snapshot,
                   HistoryService& history, RemoteSensorRegistry& remote, RemoteMetricSources& sources,
                   IMetricSourceStore& sourceStore, IPlatform& platform)
    : mConfig(config),
      mSensors(sensors),
      mSnapshot(snapshot),
      mHistory(history),
      mRemote(remote),
      mSources(sources),
      mSourceStore(sourceStore),
      mPlatform(platform) {}

uint32_t Business::clampHours(uint32_t hours) const {
    return (hours > 0 && hours < mConfig.historyHours) ? hours : mConfig.historyHours;
}

// ---------------------------------------------------------------- current

services::CurrentDto Business::getCurrent() {
    const Snapshot& cur = mSnapshot.current();
    services::CurrentDto dto;
    dto.timestamp = mPlatform.unixTime();
    dto.simulated = mSensors.anySimulated();

    // Raw metrics: those provided by a local sensor or a promoted remote one.
    const uint16_t provided = mSensors.providedMask();
    for (uint8_t m = 0; m < kMetricCount; ++m) {
        if ((provided & (1u << m)) || mSources.isPromoted(m)) {
            addMetric(dto, metricInfo(m).key, cur.raw[m]);
        }
    }
    addMetric(dto, "dewPoint", cur.derived.dewPoint);
    addMetric(dto, "absoluteHumidity", cur.derived.absoluteHumidity);
    if (!cur.derived.calculatedSurfaceHumidity.isInvalid()) {
        addMetric(dto, "calculatedSurfaceHumidity", cur.derived.calculatedSurfaceHumidity);
    }
    addMetric(dto, "comfort", cur.derived.comfort);
    addMetric(dto, "ventilation", cur.derived.ventilation);
    addMetric(dto, "moldRisk", cur.derived.moldRisk);
    addMetric(dto, "condensationRisk", cur.derived.condensationRisk);
    dto.moldRiskBasis = toString(cur.derived.moldRiskBasis);
    if (!isnan(cur.derived.moldHumidity)) {
        dto.moldDetail.present = true;
        dto.moldDetail.humidity = cur.derived.moldHumidity;
        dto.moldDetail.threshold = cur.derived.moldThreshold;
        dto.moldDetail.hoursAbove = cur.derived.moldHoursAbove;
        dto.moldDetail.persistenceHours = mConfig.thresholds.moldPersistenceHours;
    }

    for (uint8_t i = 0; i < cur.warningCount && i < services::CurrentDto::kMaxWarnings; ++i) {
        services::WarningDto& w = dto.warnings[dto.warningCount++];
        w.code = cur.warnings[i].code;
        w.severity = toString(cur.warnings[i].severity);
        w.message = cur.warnings[i].message;
    }
    return dto;
}

// ---------------------------------------------------------------- history

void Business::getHistory(uint32_t hours, services::IHistoryWriter& writer) {
    hours = clampHours(hours);

    services::HistoryInfoDto info;
    info.hours = hours;
    info.resolutionMinutes = mConfig.historyResolutionMinutes;
    writer.begin(info);

    const uint16_t first = mHistory.firstIndexInWindow(hours * 3600u);
    for (uint16_t i = first; i < mHistory.size(); ++i) {
        const Sample& s = mHistory.at(i);
        services::HistorySampleDto dto;
        dto.timestamp = s.timestamp;
        for (uint8_t m = 0; m < kMetricCount; ++m) {
            if (s.isValid(m)) {
                dto.values[dto.count].key = metricInfo(m).key;
                dto.values[dto.count].value = s.values[m];
                ++dto.count;
            }
        }
        writer.sample(dto);
    }
    writer.end();
}

services::StatisticsDto Business::getStatistics(uint32_t hours) {
    hours = clampHours(hours);
    const Statistics stats = mHistory.computeStatisticsForWindow(hours * 3600u);

    services::StatisticsDto dto;
    dto.hours = hours;
    for (uint8_t m = 0; m < kMetricCount; ++m) {
        if (!stats.valid[m]) continue;
        services::StatisticsDto::Entry& e = dto.entries[dto.count++];
        e.key = metricInfo(m).key;
        e.min = stats.min[m];
        e.max = stats.max[m];
        e.mean = stats.mean[m];
        e.count = stats.count[m];
    }
    return dto;
}

// ---------------------------------------------------------------- sensors

void Business::getSensors(const SensorVisitor& visit) {
    const uint32_t now = mPlatform.nowMs();

    for (uint8_t i = 0; i < mSensors.count(); ++i) {
        const ISensor* s = mSensors.at(i);
        services::SensorDto dto;
        dto.name = s->name();
        dto.metrics = s->metrics();
        dto.status = toString(s->status());
        dto.lastError = s->lastError();
        dto.intervalMs = mSensors.intervalOf(i);
        const uint32_t age = mSensors.ageMs(i, now);
        dto.hasLastRead = age != UINT32_MAX;
        dto.lastReadAgeMs = dto.hasLastRead ? age : 0;
        dto.simulated = s->isSimulated();
        dto.remote = false;
        visit(dto);
    }

    mRemote.purge(now);
    char names[RemoteSensorRegistry::kMaxReadings * RemoteSensorRegistry::kNameLen];
    for (uint8_t i = 0; i < mRemote.deviceCount(); ++i) {
        const RemoteSensorRegistry::Device* d = mRemote.deviceAt(i);

        // Comma separated names of the device's values.
        size_t len = 0;
        names[0] = '\0';
        for (uint8_t r = 0; r < d->count; ++r) {
            const size_t n = strlen(d->readings[r].name);
            if (len + n + 2 > sizeof(names)) break;
            if (r) names[len++] = ',';
            memcpy(names + len, d->readings[r].name, n);
            len += n;
            names[len] = '\0';
        }

        services::SensorDto dto;
        dto.name = d->id;
        dto.metrics = names;
        dto.status = toString(mRemote.statusOf(*d, now));
        dto.lastError = "";
        dto.intervalMs = d->intervalMs;
        dto.hasLastRead = true;
        dto.lastReadAgeMs = mRemote.ageMs(*d, now);
        dto.simulated = false;
        dto.remote = true;
        visit(dto);
    }
}

// ---------------------------------------------------------------- status/config

services::StatusDto Business::getStatus() {
    services::StatusDto dto;
    const IPlatform::NetworkInfo net = mPlatform.network();

    dto.timestamp = mPlatform.unixTime();
    dto.hostname = mConfig.hostname;
    strncpy(dto.ip, net.ip, sizeof(dto.ip) - 1);
    dto.wifiConnected = net.connected;
    dto.apMode = net.apMode;
    dto.standalone = net.standalone;
    dto.mdns = net.mdns;
    dto.signalStrengthDbm = net.rssi;
    dto.uptimeSeconds = mPlatform.uptimeSeconds();
    dto.freeHeap = mPlatform.freeHeap();
    dto.heapFragmentation = mPlatform.heapFragmentation();
    mPlatform.resetReason(dto.resetReason, sizeof(dto.resetReason));
    dto.freeStorage = mPlatform.freeStorage();
    dto.ntpSynced = mPlatform.timeSynced();
    dto.firmwareVersion = mConfig.firmwareVersion;
    dto.sensorCount = mSensors.count();
    mRemote.purge(mPlatform.nowMs());
    dto.remoteDeviceCount = mRemote.deviceCount();
    dto.historySamples = mHistory.size();
    dto.simulated = mSensors.anySimulated();
    return dto;
}

services::ConfigDto Business::getConfig() {
    services::ConfigDto dto;
    dto.deviceName = mConfig.deviceName;
    dto.hostname = mConfig.hostname;
    dto.firmwareVersion = mConfig.firmwareVersion;
    dto.dashboardRefreshMs = mConfig.dashboardRefreshMs;
    dto.defaultSamplingMs = mConfig.defaultSamplingMs;
    dto.historyHours = mConfig.historyHours;
    dto.historyResolutionMinutes = mConfig.historyResolutionMinutes;
    dto.simulated = mSensors.anySimulated();

    const AppConfig::Thresholds& t = mConfig.thresholds;
    dto.thresholds.highHumidity = t.highHumidity;
    dto.thresholds.veryHighHumidity = t.veryHighHumidity;
    dto.thresholds.lowHumidity = t.lowHumidity;
    dto.thresholds.comfortLow = t.comfortLow;
    dto.thresholds.comfortHigh = t.comfortHigh;
    dto.thresholds.moldHumidity = t.moldHumidity;
    dto.thresholds.moldSurfaceHumidity = t.moldSurfaceHumidity;
    dto.thresholds.moldPersistenceHours = t.moldPersistenceHours;
    dto.thresholds.condensationMargin = t.condensationMargin;
    dto.thresholds.ventilationGood = t.ventilationGood;
    dto.thresholds.ventilationPoor = t.ventilationPoor;
    dto.thresholds.pm25High = t.pm25High;
    return dto;
}

// ---------------------------------------------------------------- remote

void Business::getRemote(const RemoteDeviceVisitor& visit) {
    const uint32_t now = mPlatform.nowMs();
    mRemote.purge(now);

    for (uint8_t i = 0; i < mRemote.deviceCount(); ++i) {
        const RemoteSensorRegistry::Device* d = mRemote.deviceAt(i);
        services::RemoteDeviceDto dto;
        dto.device = d->id;
        dto.status = toString(mRemote.statusOf(*d, now));
        dto.ageSeconds = mRemote.ageMs(*d, now) / 1000u;
        dto.intervalSeconds = d->intervalMs / 1000u;
        dto.updates = d->updates;
        for (uint8_t r = 0; r < d->count && r < services::RemoteDeviceDto::kMaxSensors; ++r) {
            services::RemoteReadingDto& s = dto.sensors[dto.count++];
            s.name = d->readings[r].name;
            s.unit = d->readings[r].unit;
            s.tag = d->readings[r].tag == RemoteSensorRegistry::kNoTag ? nullptr
                                                                         : metricInfo(d->readings[r].tag).key;
            s.hasValue = true;
            s.value = d->readings[r].value;
        }
        visit(dto);
    }
}

services::RemotePostResultDto Business::postRemote(const services::RemotePostRequestDto& req) {
    if (!RemoteSensorRegistry::isValidId(req.device)) {
        return invalid("'device' required: 1-23 chars, letters, digits, '.', '_', '-'");
    }

    uint32_t intervalMs = 0; // 0 = registry default
    if (req.hasInterval) {
        if (!req.intervalIsNumber || !isfinite(req.intervalSeconds) || !(req.intervalSeconds > 0.0f)) {
            return invalid("'interval' must be a positive number of seconds");
        }
        // Clamp before converting, so huge values cannot overflow.
        const float maxSeconds = (float)(RemoteSensorRegistry::kMaxIntervalMs / 1000u);
        const float seconds = req.intervalSeconds > maxSeconds ? maxSeconds : req.intervalSeconds;
        intervalMs = (uint32_t)(seconds * 1000.0f);
    }

    if (!req.sensorsIsArray || req.sensorsInPayload == 0 ||
        req.sensorsInPayload > RemoteSensorRegistry::kMaxReadings || req.count != req.sensorsInPayload) {
        return invalid("'sensors' must be an array of 1-8 items");
    }

    RemoteSensorRegistry::Reading readings[RemoteSensorRegistry::kMaxReadings];
    for (uint8_t i = 0; i < req.count; ++i) {
        const services::RemoteReadingDto& s = req.sensors[i];
        if (!RemoteSensorRegistry::isValidName(s.name)) {
            return invalid("each sensor needs a 'name' of 1-23 bytes");
        }
        if (!RemoteSensorRegistry::isValidUnit(s.unit)) {
            return invalid("each sensor needs a 'unit' string of 0-11 bytes (\"\" if none)");
        }
        if (!s.hasValue || !isfinite(s.value)) {
            return invalid("each sensor needs a numeric 'value'");
        }
        // Optional tag: a metric key; at most one value per tag.
        uint8_t tag = RemoteSensorRegistry::kNoTag;
        if (s.tag != nullptr && s.tag[0] != '\0') {
            tag = metricIdFromKey(s.tag, strlen(s.tag));
            if (tag == kMetricCount) {
                return invalid("unknown 'tag': use a metric key, e.g. surfaceTemperature or surfaceHumidity");
            }
            for (uint8_t j = 0; j < i; ++j) {
                if (readings[j].tag == tag) return invalid("each 'tag' can be used by one value only");
            }
        }
        readings[i].tag = tag;
        // Lengths already validated: the copies always fit.
        strncpy(readings[i].name, s.name, sizeof(readings[i].name) - 1);
        readings[i].name[sizeof(readings[i].name) - 1] = '\0';
        strncpy(readings[i].unit, s.unit, sizeof(readings[i].unit) - 1);
        readings[i].unit[sizeof(readings[i].unit) - 1] = '\0';
        readings[i].value = s.value;
    }

    services::RemotePostResultDto result;
    switch (mRemote.update(req.device, readings, req.count, intervalMs, mPlatform.nowMs())) {
        case RemoteSensorRegistry::UpdateResult::Ok:
            result.status = services::RemotePostStatus::Ok;
            result.device = req.device;
            result.accepted = req.count;
            return result;
        case RemoteSensorRegistry::UpdateResult::Full:
            result.status = services::RemotePostStatus::Full;
            result.error = "too many remote devices (max 8)";
            return result;
        default:
            return invalid("invalid payload");
    }
}

// ---------------------------------------------------------------- promotions

void Business::getPromotions(const PromotionVisitor& visit) {
    const uint32_t now = mPlatform.nowMs();
    const Snapshot& cur = mSnapshot.current();
    for (uint8_t i = 0; i < RemoteMetricSources::kCount; ++i) {
        const uint8_t m = RemoteMetricSources::metricAt(i);
        services::PromotionDto dto;
        dto.metric = metricInfo(m).key;
        dto.device = mSources.deviceFor(m);
        dto.unit = metricInfo(m).unit;
        if (dto.device[0] != '\0') {
            // Fresh from the registry (the snapshot may be up to 1 s old).
            const RemoteSensorRegistry::Device* d = mRemote.findDevice(dto.device);
            const RemoteSensorRegistry::Reading* r = d ? RemoteSensorRegistry::taggedReading(*d, m) : nullptr;
            if (r != nullptr) {
                dto.status = toString(mRemote.statusOf(*d, now));
                dto.hasValue = true;
                dto.value = r->value;
            } else {
                dto.status = toString(cur.raw[m].status);
            }
        }
        visit(dto);
    }
}

services::PromotionResultDto Business::promote(const services::PromotionRequestDto& req) {
    const uint8_t m = promotableMetric(req.metric);
    if (m == kMetricCount) {
        return promotionResult(services::PromotionStatus::Invalid,
                               "'metric' must be surfaceTemperature or surfaceHumidity");
    }
    const RemoteSensorRegistry::Device* d = mRemote.findDevice(req.device);
    if (d == nullptr) {
        return promotionResult(services::PromotionStatus::NotFound, "no remote device with this id");
    }
    if (RemoteSensorRegistry::taggedReading(*d, m) == nullptr) {
        return promotionResult(services::PromotionStatus::NotTagged,
                               "the device sends no value tagged with this metric");
    }
    RemoteMetricSources updated = mSources;
    updated.set(m, d->id);
    if (!mSourceStore.save(updated)) {
        return promotionResult(services::PromotionStatus::StoreFailed, "could not save the promotion");
    }
    mSources = updated;
    return promotionResult(services::PromotionStatus::Ok);
}

services::PromotionResultDto Business::demote(const char* metric) {
    const uint8_t m = promotableMetric(metric);
    if (m == kMetricCount) {
        return promotionResult(services::PromotionStatus::Invalid,
                               "'metric' must be surfaceTemperature or surfaceHumidity");
    }
    RemoteMetricSources updated = mSources;
    updated.clear(m);
    if (!mSourceStore.save(updated)) {
        return promotionResult(services::PromotionStatus::StoreFailed, "could not save the change");
    }
    mSources = updated;
    return promotionResult(services::PromotionStatus::Ok);
}

} // namespace airmonitor::domain::business
