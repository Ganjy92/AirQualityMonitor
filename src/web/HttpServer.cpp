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
#include "services/RemoteSensorRegistry.h"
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
                       SensorManager& sensors, RemoteSensorRegistry& remote, WifiManager& wifi,
                       TimeService& time)
    : mServer(port),
      mConfig(config),
      mApi(api),
      mHistory(history),
      mSensors(sensors),
      mRemote(remote),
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
    mServer.on("/api/v1/remote", HTTP_POST, [this]() { handleApiRemotePost(); });
    mServer.on("/api/v1/remote", HTTP_GET, [this]() { handleApiRemoteGet(); });
    // Needed to read the X-Api-Key header in handleApiRemotePost().
    mServer.collectHeaders("X-Api-Key");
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
        o["remote"] = false;
    }

    // Remote devices, listed the same way.
    mRemote.purge(now);
    for (uint8_t i = 0; i < mRemote.deviceCount(); ++i) {
        const RemoteSensorRegistry::Device* d = mRemote.deviceAt(i);
        String names;
        for (uint8_t r = 0; r < d->count; ++r) {
            if (r) names += ',';
            names += d->readings[r].name;
        }
        JsonObject o = arr.add<JsonObject>();
        o["name"] = d->id;
        o["metrics"] = names;
        o["status"] = toString(mRemote.statusOf(*d, now));
        o["lastError"] = "";
        o["intervalMs"] = d->intervalMs;
        o["lastReadAgeMs"] = mRemote.ageMs(*d, now);
        o["simulated"] = false;
        o["remote"] = true;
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
    mRemote.purge(millis());
    doc["remoteDeviceCount"] = mRemote.deviceCount();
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

void HttpServer::sendError(int code, const char* message) {
    JsonDocument doc;
    doc["error"] = message;
    String body;
    serializeJson(doc, body);
    sendJson(body, code);
}

// POST /api/v1/remote
//
// {
//   "device": "balcony",                  required, 1..23 chars [A-Za-z0-9._-]
//   "interval": 60,                       optional, seconds between posts
//   "sensors": [                          required, 1..8 items
//     { "name": "Temperatura", "value": 12.4, "unit": "°C" }
//   ]
// }
//
// Each post replaces all the values of that device.
void HttpServer::handleApiRemotePost() {
    static constexpr size_t kMaxBody = 2048;

    if (mConfig.remoteApiKey != nullptr && mConfig.remoteApiKey[0] != '\0' &&
        mServer.header("X-Api-Key") != mConfig.remoteApiKey) {
        sendError(401, "missing or wrong X-Api-Key");
        return;
    }
    if (!mServer.hasArg("plain")) {
        sendError(400, "empty body: send a JSON payload");
        return;
    }
    const String& body = mServer.arg("plain");
    if (body.length() > kMaxBody) {
        sendError(413, "payload too large (max 2048 bytes)");
        return;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body) != DeserializationError::Ok) {
        sendError(400, "invalid JSON");
        return;
    }

    const char* device = doc["device"] | (const char*)nullptr;
    if (!RemoteSensorRegistry::isValidId(device)) {
        sendError(400, "'device' required: 1-23 chars, letters, digits, '.', '_', '-'");
        return;
    }

    uint32_t intervalMs = 0;
    if (!doc["interval"].isNull()) {
        if (!doc["interval"].is<float>() || !(doc["interval"].as<float>() > 0.0f)) {
            sendError(400, "'interval' must be a positive number of seconds");
            return;
        }
        intervalMs = (uint32_t)(doc["interval"].as<float>() * 1000.0f);
    }

    JsonArrayConst sensors = doc["sensors"].as<JsonArrayConst>();
    if (sensors.isNull() || sensors.size() == 0 || sensors.size() > RemoteSensorRegistry::kMaxReadings) {
        sendError(400, "'sensors' must be an array of 1-8 items");
        return;
    }

    RemoteSensorRegistry::Reading readings[RemoteSensorRegistry::kMaxReadings];
    uint8_t count = 0;
    for (JsonObjectConst s : sensors) {
        const char* name = s["name"] | (const char*)nullptr;
        const char* unit = s["unit"] | (const char*)nullptr;
        if (!RemoteSensorRegistry::isValidName(name)) {
            sendError(400, "each sensor needs a 'name' of 1-23 bytes");
            return;
        }
        if (!RemoteSensorRegistry::isValidUnit(unit)) {
            sendError(400, "each sensor needs a 'unit' string of 0-11 bytes (\"\" if none)");
            return;
        }
        if (!s["value"].is<float>() || !isfinite(s["value"].as<float>())) {
            sendError(400, "each sensor needs a numeric 'value'");
            return;
        }
        RemoteSensorRegistry::Reading& r = readings[count++];
        strncpy(r.name, name, sizeof(r.name) - 1);
        r.name[sizeof(r.name) - 1] = '\0';
        strncpy(r.unit, unit, sizeof(r.unit) - 1);
        r.unit[sizeof(r.unit) - 1] = '\0';
        r.value = s["value"].as<float>();
    }

    switch (mRemote.update(device, readings, count, intervalMs, millis())) {
        case RemoteSensorRegistry::UpdateResult::Ok:
            break;
        case RemoteSensorRegistry::UpdateResult::Full:
            sendError(507, "too many remote devices (max 8)");
            return;
        default:
            sendError(400, "invalid payload");
            return;
    }

    JsonDocument out;
    out["ok"] = true;
    out["device"] = device;
    out["accepted"] = count;
    String resp;
    serializeJson(out, resp);
    sendJson(resp);
}

// GET /api/v1/remote
void HttpServer::handleApiRemoteGet() {
    const uint32_t now = millis();
    mRemote.purge(now);

    JsonDocument doc;
    JsonArray devices = doc["devices"].to<JsonArray>();
    for (uint8_t i = 0; i < mRemote.deviceCount(); ++i) {
        const RemoteSensorRegistry::Device* d = mRemote.deviceAt(i);
        JsonObject o = devices.add<JsonObject>();
        o["device"] = d->id;
        o["status"] = toString(mRemote.statusOf(*d, now));
        o["ageSeconds"] = mRemote.ageMs(*d, now) / 1000u;
        o["intervalSeconds"] = d->intervalMs / 1000u;
        o["updates"] = d->updates;
        JsonArray sensors = o["sensors"].to<JsonArray>();
        for (uint8_t r = 0; r < d->count; ++r) {
            JsonObject s = sensors.add<JsonObject>();
            s["name"] = d->readings[r].name;
            s["value"] = round2(d->readings[r].value);
            s["unit"] = d->readings[r].unit;
        }
    }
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
