#include "MetricSourcesJson.h"

#include <ArduinoJson.h>

namespace airmonitor::platform::sourcesjson {

using domain::business::metricInfo;
using domain::business::RemoteMetricSources;

namespace {
constexpr int kVersion = 1;
}

size_t write(const RemoteMetricSources& in, char* buf, size_t size) {
    JsonDocument doc;
    doc["v"] = kVersion;
    for (uint8_t i = 0; i < RemoteMetricSources::kCount; ++i) {
        const uint8_t m = RemoteMetricSources::metricAt(i);
        doc[metricInfo(m).key] = in.deviceFor(m);
    }
    if (measureJson(doc) >= size) return 0;
    return serializeJson(doc, buf, size);
}

bool read(const char* text, size_t length, RemoteMetricSources& out) {
    JsonDocument doc;
    if (deserializeJson(doc, text, length) != DeserializationError::Ok) return false;
    if (!doc.is<JsonObjectConst>() || doc["v"].as<int>() != kVersion) return false;
    RemoteMetricSources result;
    for (uint8_t i = 0; i < RemoteMetricSources::kCount; ++i) {
        const uint8_t m = RemoteMetricSources::metricAt(i);
        JsonVariantConst id = doc[metricInfo(m).key];
        if (id.is<const char*>()) result.set(m, id.as<const char*>()); // "" or invalid: stays local
    }
    out = result;
    return true;
}

} // namespace airmonitor::platform::sourcesjson
