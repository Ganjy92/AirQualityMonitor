#include "HttpServer.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include "network/WifiManager.h"
#include "sensors/SensorManager.h"
#include "services/ApiLayer.h"
#include "services/HistoryService.h"
#include "services/TimeService.h"

namespace airmonitor {

namespace {

float round2(float v) { return roundf(v * 100.0f) / 100.0f; }

void putMetric(JsonObject parent, const char* key, const MetricValue& v) {
    JsonObject o = parent[key].to<JsonObject>();
    if (v.isInvalid()) {
        o["value"] = nullptr;
    } else {
        o["value"] = round2(v.value);
    }
    o["unit"] = v.unit;
    o["status"] = toString(v.status);
}

} // namespace

HttpServer::HttpServer(uint16_t port, const AppConfig& config, ApiLayer& api, HistoryService& history,
                       SensorManager& sensors, WifiManager& wifi, TimeService& time)
    : mServer(port),
      mConfig(config),
      mApi(api),
      mHistory(history),
      mSensors(sensors),
      mWifi(wifi),
      mTime(time) {}

void HttpServer::begin() {
    // Handlers are matched in registration order: API first, static last.
    mServer.on("/", HTTP_GET, [this]() { handleIndex(); });
    mServer.on("/api/v1/current", HTTP_GET, [this]() { handleApiCurrent(); });
    mServer.on("/api/v1/history", HTTP_GET, [this]() { handleApiHistory(); });
    mServer.on("/api/v1/statistics", HTTP_GET, [this]() { handleApiStatistics(); });
    mServer.on("/api/v1/sensors", HTTP_GET, [this]() { handleApiSensors(); });
    mServer.on("/api/v1/status", HTTP_GET, [this]() { handleApiStatus(); });
    mServer.on("/api/v1/config", HTTP_GET, [this]() { handleApiConfig(); });
    if (mFsMounted) {
        mServer.serveStatic("/css", LittleFS, "/css", "max-age=3600");
        mServer.serveStatic("/js", LittleFS, "/js", "max-age=3600");
    }
    mServer.onNotFound([this]() { handleNotFound(); });
    mServer.begin();
}

void HttpServer::handleClient() { mServer.handleClient(); }

void HttpServer::sendJson(const String& body, int code) {
    mServer.sendHeader("Cache-Control", "no-store");
    mServer.send(code, "application/json", body);
}

uint32_t HttpServer::hoursArg() {
    uint32_t hours = mConfig.historyHours;
    if (mServer.hasArg("hours")) {
        const long h = mServer.arg("hours").toInt();
        if (h > 0 && (uint32_t)h < hours) {
            hours = (uint32_t)h;
        }
    }
    return hours;
}

void HttpServer::handleIndex() {
    File f = mFsMounted ? LittleFS.open("/index.html", "r") : File();
    if (!f) {
        mServer.send(500, "text/plain",
                     "Dashboard non trovata: caricare il filesystem LittleFS "
                     "(PlatformIO > Upload Filesystem Image). L'API /api/v1/* funziona comunque.");
        return;
    }
    mServer.sendHeader("Cache-Control", "no-cache");
    mServer.streamFile(f, "text/html");
    f.close();
}

void HttpServer::handleApiCurrent() {
    const ApiInputs& cur = mApi.current();
    JsonDocument doc;
    doc["timestamp"] = (uint32_t)time(nullptr);
    doc["simulated"] = mSensors.anySimulated();

    JsonObject metricsObj = doc["metrics"].to<JsonObject>();
    const uint16_t provided = mSensors.providedMask();
    for (uint8_t m = 0; m < kMetricCount; ++m) {
        if (provided & (1u << m)) {
            putMetric(metricsObj, metricInfo(m).key, cur.raw[m]);
        }
    }
    putMetric(metricsObj, "dewPoint", cur.derived.dewPoint);
    putMetric(metricsObj, "absoluteHumidity", cur.derived.absoluteHumidity);
    putMetric(metricsObj, "comfort", cur.derived.comfort);
    putMetric(metricsObj, "ventilation", cur.derived.ventilation);
    putMetric(metricsObj, "moldRisk", cur.derived.moldRisk);
    putMetric(metricsObj, "condensationRisk", cur.derived.condensationRisk);

    JsonArray warnings = doc["warnings"].to<JsonArray>();
    for (uint8_t i = 0; i < cur.warningCount; ++i) {
        JsonObject w = warnings.add<JsonObject>();
        w["code"] = cur.warnings[i].code;
        w["severity"] = toString(cur.warnings[i].severity);
        w["message"] = cur.warnings[i].message;
    }

    String body;
    serializeJson(doc, body);
    sendJson(body);
}

void HttpServer::handleApiHistory() {
    // Up to 288 samples do not fit comfortably in RAM as one JSON string, so
    // the response is streamed sample by sample (chunked transfer encoding).
    const uint32_t hours = hoursArg();
    const uint16_t first = mHistory.firstIndexInWindow(hours * 3600u);

    mServer.sendHeader("Cache-Control", "no-store");
    mServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
    mServer.send(200, "application/json", "");

    char buf[1024];
    size_t len = snprintf(buf, sizeof(buf), "{\"hours\":%lu,\"resolutionMinutes\":%lu,\"samples\":[",
                          (unsigned long)hours, (unsigned long)mConfig.historyResolutionMinutes);

    char item[320];
    for (uint16_t i = first; i < mHistory.size(); ++i) {
        const Sample& s = mHistory.at(i);
        JsonDocument d;
        d["timestamp"] = s.timestamp;
        for (uint8_t m = 0; m < kMetricCount; ++m) {
            if (s.isValid(m)) {
                d[metricInfo(m).key] = round2(s.values[m]);
            }
        }
        const size_t n = serializeJson(d, item, sizeof(item));
        if (len + n + 2 >= sizeof(buf)) {
            mServer.sendContent(buf, len);
            len = 0;
        }
        if (i != first) {
            buf[len++] = ',';
        }
        memcpy(buf + len, item, n);
        len += n;
    }
    const char* tail = "]}";
    memcpy(buf + len, tail, 2);
    len += 2;
    mServer.sendContent(buf, len);
    mServer.sendContent(emptyString); // terminate the chunked response
}

void HttpServer::handleApiStatistics() {
    const uint32_t hours = hoursArg();
    const Statistics stats = mHistory.computeStatisticsForWindow(hours * 3600u);

    JsonDocument doc;
    doc["hours"] = hours;
    JsonObject out = doc["statistics"].to<JsonObject>();
    for (uint8_t m = 0; m < kMetricCount; ++m) {
        if (!stats.valid[m]) continue;
        JsonObject o = out[metricInfo(m).key].to<JsonObject>();
        o["min"] = round2(stats.min[m]);
        o["max"] = round2(stats.max[m]);
        o["mean"] = round2(stats.mean[m]);
        o["count"] = stats.count[m];
    }
    String body;
    serializeJson(doc, body);
    sendJson(body);
}

void HttpServer::handleApiSensors() {
    const uint32_t now = millis();
    JsonDocument doc;
    JsonArray arr = doc["sensors"].to<JsonArray>();
    for (uint8_t i = 0; i < mSensors.count(); ++i) {
        const ISensor* s = mSensors.at(i);
        JsonObject o = arr.add<JsonObject>();
        o["name"] = s->name();
        o["metrics"] = s->metrics();
        o["status"] = toString(s->status());
        o["lastError"] = s->lastError();
        o["intervalMs"] = mSensors.intervalOf(i);
        const uint32_t age = mSensors.ageMs(i, now);
        if (age == UINT32_MAX) {
            o["lastReadAgeMs"] = nullptr;
        } else {
            o["lastReadAgeMs"] = age;
        }
        o["simulated"] = s->isSimulated();
    }
    String body;
    serializeJson(doc, body);
    sendJson(body);
}

void HttpServer::handleApiStatus() {
    JsonDocument doc;
    const time_t now = time(nullptr);
    doc["timestamp"] = (uint32_t)now;
    doc["hostname"] = mConfig.hostname;
    doc["ip"] = mWifi.ipAddress();
    doc["wifiConnected"] = mWifi.isConnected();
    doc["apMode"] = mWifi.isApActive();
    doc["mdns"] = mWifi.mdnsActive();
    doc["signalStrengthDbm"] = mWifi.rssi();
    doc["uptimeSeconds"] = mTime.uptimeSeconds();
    doc["freeHeap"] = ESP.getFreeHeap();
    doc["heapFragmentation"] = ESP.getHeapFragmentation();
    doc["resetReason"] = ESP.getResetReason();

    uint32_t freeStorage = 0;
    if (mFsMounted) {
        FSInfo info;
        if (LittleFS.info(info)) {
            freeStorage = (uint32_t)(info.totalBytes - info.usedBytes);
        }
    }
    doc["freeStorage"] = freeStorage;
    doc["ntpSynced"] = TimeService::isEpochValid(now);
    doc["firmwareVersion"] = mConfig.firmwareVersion;
    doc["sensorCount"] = mSensors.count();
    doc["historySamples"] = mHistory.size();
    doc["simulated"] = mSensors.anySimulated();

    String body;
    serializeJson(doc, body);
    sendJson(body);
}

void HttpServer::handleApiConfig() {
    JsonDocument doc;
    doc["deviceName"] = mConfig.deviceName;
    doc["hostname"] = mConfig.hostname;
    doc["firmwareVersion"] = mConfig.firmwareVersion;
    doc["dashboardRefreshMs"] = mConfig.dashboardRefreshMs;
    doc["defaultSamplingMs"] = mConfig.defaultSamplingMs;
    doc["historyHours"] = mConfig.historyHours;
    doc["historyResolutionMinutes"] = mConfig.historyResolutionMinutes;
    doc["simulated"] = mSensors.anySimulated();

    JsonObject th = doc["thresholds"].to<JsonObject>();
    th["highHumidity"] = mConfig.thresholds.highHumidity;
    th["veryHighHumidity"] = mConfig.thresholds.veryHighHumidity;
    th["comfortLow"] = mConfig.thresholds.comfortLow;
    th["comfortHigh"] = mConfig.thresholds.comfortHigh;
    th["moldHumidity"] = mConfig.thresholds.moldHumidity;
    th["moldPersistenceHours"] = mConfig.thresholds.moldPersistenceHours;
    th["condensationMargin"] = mConfig.thresholds.condensationMargin;
    th["ventilationGood"] = mConfig.thresholds.ventilationGood;
    th["ventilationPoor"] = mConfig.thresholds.ventilationPoor;
    th["pm25High"] = mConfig.thresholds.pm25High;

    String body;
    serializeJson(doc, body);
    sendJson(body);
}

void HttpServer::handleNotFound() {
    if (mServer.uri().startsWith("/api/")) {
        sendJson("{\"error\":\"not found\"}", 404);
    } else {
        mServer.send(404, "text/plain", "Not Found");
    }
}

} // namespace airmonitor
