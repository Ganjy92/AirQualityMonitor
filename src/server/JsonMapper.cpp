#include "JsonMapper.h"

#include <math.h>
#include <stdio.h>

namespace airmonitor::server::json {

namespace {

float round2(float v) { return roundf(v * 100.0f) / 100.0f; }

const char* stringOrNull(JsonVariantConst v) { return v.is<const char*>() ? v.as<const char*>() : nullptr; }

} // namespace

void write(const dto::CurrentDto& in, JsonDocument& out) {
    out["timestamp"] = in.timestamp;
    out["simulated"] = in.simulated;
    out["moldRiskBasis"] = in.moldRiskBasis;
    if (in.moldDetail.present) {
        JsonObject md = out["moldRiskDetail"].to<JsonObject>();
        md["humidity"] = round2(in.moldDetail.humidity);
        md["threshold"] = round2(in.moldDetail.threshold);
        md["hoursAbove"] = round2(in.moldDetail.hoursAbove);
        md["persistenceHours"] = round2(in.moldDetail.persistenceHours);
    } else {
        out["moldRiskDetail"] = nullptr;
    }

    JsonObject metrics = out["metrics"].to<JsonObject>();
    for (uint8_t i = 0; i < in.metricCount; ++i) {
        const dto::MetricDto& m = in.metrics[i];
        JsonObject o = metrics[m.key].to<JsonObject>();
        if (m.hasValue) {
            o["value"] = round2(m.value);
        } else {
            o["value"] = nullptr;
        }
        o["unit"] = m.unit;
        o["status"] = m.status;
    }

    JsonArray warnings = out["warnings"].to<JsonArray>();
    for (uint8_t i = 0; i < in.warningCount; ++i) {
        JsonObject w = warnings.add<JsonObject>();
        w["code"] = in.warnings[i].code;
        w["severity"] = in.warnings[i].severity;
        w["message"] = in.warnings[i].message;
    }
}

void write(const dto::StatisticsDto& in, JsonDocument& out) {
    out["hours"] = in.hours;
    JsonObject stats = out["statistics"].to<JsonObject>();
    for (uint8_t i = 0; i < in.count; ++i) {
        const dto::StatisticsDto::Entry& e = in.entries[i];
        JsonObject o = stats[e.key].to<JsonObject>();
        o["min"] = round2(e.min);
        o["max"] = round2(e.max);
        o["mean"] = round2(e.mean);
        o["count"] = e.count;
    }
}

void write(const dto::StatusDto& in, JsonDocument& out) {
    out["timestamp"] = in.timestamp;
    out["hostname"] = in.hostname;
    out["ip"] = in.ip;
    out["wifiConnected"] = in.wifiConnected;
    out["apMode"] = in.apMode;
    out["standalone"] = in.standalone;
    out["mdns"] = in.mdns;
    out["signalStrengthDbm"] = in.signalStrengthDbm;
    out["uptimeSeconds"] = in.uptimeSeconds;
    out["freeHeap"] = in.freeHeap;
    out["heapFragmentation"] = in.heapFragmentation;
    out["resetReason"] = in.resetReason;
    out["freeStorage"] = in.freeStorage;
    out["ntpSynced"] = in.ntpSynced;
    out["firmwareVersion"] = in.firmwareVersion;
    out["sensorCount"] = in.sensorCount;
    out["remoteDeviceCount"] = in.remoteDeviceCount;
    out["historySamples"] = in.historySamples;
    out["simulated"] = in.simulated;
}

void write(const dto::ConfigDto& in, JsonDocument& out) {
    out["deviceName"] = in.deviceName;
    out["hostname"] = in.hostname;
    out["firmwareVersion"] = in.firmwareVersion;
    out["dashboardRefreshMs"] = in.dashboardRefreshMs;
    out["defaultSamplingMs"] = in.defaultSamplingMs;
    out["historyHours"] = in.historyHours;
    out["historyResolutionMinutes"] = in.historyResolutionMinutes;
    out["simulated"] = in.simulated;

    JsonObject th = out["thresholds"].to<JsonObject>();
    th["highHumidity"] = in.thresholds.highHumidity;
    th["veryHighHumidity"] = in.thresholds.veryHighHumidity;
    th["lowHumidity"] = in.thresholds.lowHumidity;
    th["comfortLow"] = in.thresholds.comfortLow;
    th["comfortHigh"] = in.thresholds.comfortHigh;
    th["moldHumidity"] = in.thresholds.moldHumidity;
    th["moldSurfaceHumidity"] = in.thresholds.moldSurfaceHumidity;
    th["moldPersistenceHours"] = in.thresholds.moldPersistenceHours;
    th["condensationMargin"] = in.thresholds.condensationMargin;
    th["ventilationGood"] = in.thresholds.ventilationGood;
    th["ventilationPoor"] = in.thresholds.ventilationPoor;
    th["pm25High"] = in.thresholds.pm25High;
}

void write(const dto::RemotePostResultDto& in, JsonDocument& out) {
    if (in.status != dto::RemotePostStatus::Ok) {
        writeError(in.error, out);
        return;
    }
    out["ok"] = true;
    out["device"] = in.device;
    out["accepted"] = in.accepted;
}

void write(const dto::SensorDto& in, JsonObject out) {
    out["name"] = in.name;
    out["metrics"] = in.metrics;
    out["status"] = in.status;
    out["lastError"] = in.lastError;
    out["intervalMs"] = in.intervalMs;
    if (in.hasLastRead) {
        out["lastReadAgeMs"] = in.lastReadAgeMs;
    } else {
        out["lastReadAgeMs"] = nullptr;
    }
    out["simulated"] = in.simulated;
    out["remote"] = in.remote;
}

void write(const dto::RemoteDeviceDto& in, JsonObject out) {
    out["device"] = in.device;
    out["status"] = in.status;
    out["ageSeconds"] = in.ageSeconds;
    out["intervalSeconds"] = in.intervalSeconds;
    out["updates"] = in.updates;
    JsonArray sensors = out["sensors"].to<JsonArray>();
    for (uint8_t i = 0; i < in.count; ++i) {
        JsonObject s = sensors.add<JsonObject>();
        s["name"] = in.sensors[i].name;
        s["value"] = round2(in.sensors[i].value);
        s["unit"] = in.sensors[i].unit;
        if (in.sensors[i].tag != nullptr) s["tag"] = in.sensors[i].tag;
    }
}

void write(const dto::PromotionDto& in, JsonObject out) {
    out["metric"] = in.metric;
    if (in.device[0] != '\0') {
        out["device"] = in.device;
    } else {
        out["device"] = nullptr;
    }
    out["status"] = in.status;
    if (in.hasValue) {
        out["value"] = round2(in.value);
    } else {
        out["value"] = nullptr;
    }
    out["unit"] = in.unit;
}

void write(const dto::PromotionResultDto& in, JsonDocument& out) {
    if (in.status != dto::PromotionStatus::Ok) {
        writeError(in.error, out);
        return;
    }
    out["ok"] = true;
}

size_t writeHistoryHeader(const dto::HistoryInfoDto& in, char* buf, size_t size) {
    const int n = snprintf(buf, size, "{\"hours\":%lu,\"resolutionMinutes\":%lu,\"samples\":[",
                           (unsigned long)in.hours, (unsigned long)in.resolutionMinutes);
    return (n > 0 && (size_t)n < size) ? (size_t)n : 0;
}

size_t writeHistorySample(const dto::HistorySampleDto& in, char* buf, size_t size) {
    JsonDocument d;
    d["timestamp"] = in.timestamp;
    for (uint8_t i = 0; i < in.count; ++i) {
        d[in.values[i].key] = round2(in.values[i].value);
    }
    if (measureJson(d) >= size) {
        return 0;
    }
    return serializeJson(d, buf, size);
}

void writeError(const char* message, JsonDocument& out) { out["error"] = message; }

bool readRemotePost(const char* body, size_t length, JsonDocument& doc, dto::RemotePostRequestDto& out,
                    const char*& error) {
    out = dto::RemotePostRequestDto();
    if (deserializeJson(doc, body, length) != DeserializationError::Ok) {
        error = "invalid JSON";
        return false;
    }
    if (!doc.is<JsonObjectConst>()) {
        error = "the payload must be a JSON object";
        return false;
    }

    out.device = stringOrNull(doc["device"]);

    JsonVariantConst interval = doc["interval"];
    out.hasInterval = !interval.isNull();
    out.intervalIsNumber = interval.is<float>();
    out.intervalSeconds = out.intervalIsNumber ? interval.as<float>() : 0.0f;

    JsonVariantConst sensors = doc["sensors"];
    out.sensorsIsArray = sensors.is<JsonArrayConst>();
    if (out.sensorsIsArray) {
        JsonArrayConst arr = sensors.as<JsonArrayConst>();
        out.sensorsInPayload = (uint16_t)arr.size();
        for (JsonVariantConst item : arr) {
            if (out.count >= dto::RemotePostRequestDto::kMaxSensors) break;
            dto::RemoteReadingDto& r = out.sensors[out.count++];
            r.name = stringOrNull(item["name"]);
            r.unit = stringOrNull(item["unit"]);
            r.tag = stringOrNull(item["tag"]);
            r.hasValue = item["value"].is<float>();
            r.value = r.hasValue ? item["value"].as<float>() : 0.0f;
        }
    }
    return true;
}

bool readPromotion(const char* body, size_t length, JsonDocument& doc, dto::PromotionRequestDto& out,
                   const char*& error) {
    out = dto::PromotionRequestDto();
    if (deserializeJson(doc, body, length) != DeserializationError::Ok) {
        error = "invalid JSON";
        return false;
    }
    if (!doc.is<JsonObjectConst>()) {
        error = "the payload must be a JSON object";
        return false;
    }
    out.metric = stringOrNull(doc["metric"]);
    out.device = stringOrNull(doc["device"]);
    return true;
}

} // namespace airmonitor::server::json
