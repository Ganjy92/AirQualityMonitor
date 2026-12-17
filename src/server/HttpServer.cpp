#include "HttpServer.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <string.h>

#include "server/JsonMapper.h"

namespace airmonitor::server {

namespace dto = domain::services;

namespace {

constexpr size_t kMaxRemoteBody = 2048;

// Streams GET /api/v1/history with chunked transfer encoding: up to 288
// samples do not fit comfortably in RAM as one JSON string.
class ChunkedHistoryWriter : public dto::IHistoryWriter {
  public:
    explicit ChunkedHistoryWriter(ESP8266WebServer& server) : mServer(server) {}

    void begin(const dto::HistoryInfoDto& info) override {
        mServer.sendHeader("Cache-Control", "no-store");
        mServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
        mServer.send(200, "application/json", "");
        mLen = json::writeHistoryHeader(info, mBuf, sizeof(mBuf));
    }

    void sample(const dto::HistorySampleDto& sample) override {
        char item[320];
        const size_t n = json::writeHistorySample(sample, item, sizeof(item));
        if (n == 0) return; // cannot happen with the current metric set
        if (mLen + n + 2 >= sizeof(mBuf)) flush();
        if (!mFirst) mBuf[mLen++] = ',';
        memcpy(mBuf + mLen, item, n);
        mLen += n;
        mFirst = false;
    }

    void end() override {
        const size_t n = strlen(json::kHistoryFooter);
        if (mLen + n >= sizeof(mBuf)) flush();
        memcpy(mBuf + mLen, json::kHistoryFooter, n);
        mLen += n;
        flush();
        mServer.sendContent(emptyString); // terminate the chunked response
    }

  private:
    void flush() {
        if (mLen > 0) mServer.sendContent(mBuf, mLen);
        mLen = 0;
    }

    ESP8266WebServer& mServer;
    char mBuf[1024];
    size_t mLen = 0;
    bool mFirst = true;
};

} // namespace

HttpServer::HttpServer(uint16_t port, const AppConfig& config, domain::business::IBusiness& business)
    : mServer(port), mConfig(config), mBusiness(business) {}

void HttpServer::begin() {
    // Handlers are matched in registration order: API first, static last.
    mServer.on("/", HTTP_GET, [this]() { handleIndex(); });
    mServer.on("/api/v1/current", HTTP_GET, [this]() { handleCurrent(); });
    mServer.on("/api/v1/history", HTTP_GET, [this]() { handleHistory(); });
    mServer.on("/api/v1/statistics", HTTP_GET, [this]() { handleStatistics(); });
    mServer.on("/api/v1/sensors", HTTP_GET, [this]() { handleSensors(); });
    mServer.on("/api/v1/status", HTTP_GET, [this]() { handleStatus(); });
    mServer.on("/api/v1/config", HTTP_GET, [this]() { handleConfig(); });
    mServer.on("/api/v1/remote", HTTP_GET, [this]() { handleRemoteGet(); });
    mServer.on("/api/v1/remote", HTTP_POST, [this]() { handleRemotePost(); });
    // Like the rest of the dashboard API, no key: local network only.
    mServer.on("/api/v1/remote/promotions", HTTP_GET, [this]() { handlePromotionsGet(); });
    mServer.on("/api/v1/remote/promotions", HTTP_POST, [this]() { handlePromotionsPost(); });
    mServer.on("/api/v1/remote/promotions", HTTP_DELETE, [this]() { handlePromotionsDelete(); });
    // Needed to read the X-Api-Key header in checkApiKey().
    mServer.collectHeaders("X-Api-Key");
    if (mFsMounted) {
        mServer.serveStatic("/css", LittleFS, "/css", "max-age=3600");
        mServer.serveStatic("/js", LittleFS, "/js", "max-age=3600");
    }
    mServer.onNotFound([this]() { handleNotFound(); });
    mServer.begin();
}

void HttpServer::handleClient() { mServer.handleClient(); }

// ---------------------------------------------------------------- helpers

void HttpServer::sendDocument(JsonDocument& doc, int code) {
    String body;
    serializeJson(doc, body);
    mServer.sendHeader("Cache-Control", "no-store");
    mServer.send(code, "application/json", body);
}

void HttpServer::sendError(int code, const char* message) {
    JsonDocument doc;
    json::writeError(message, doc);
    sendDocument(doc, code);
}

uint32_t HttpServer::hoursArg() {
    if (!mServer.hasArg("hours")) return 0;
    const long h = mServer.arg("hours").toInt();
    return h > 0 ? (uint32_t)h : 0;
}

bool HttpServer::checkApiKey() {
    const char* key = mConfig.remoteApiKey;
    if (key == nullptr || key[0] == '\0') return true; // no key configured
    if (mServer.header("X-Api-Key") == key) return true;
    sendError(401, "missing or wrong X-Api-Key");
    return false;
}

// ---------------------------------------------------------------- routes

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

void HttpServer::handleCurrent() {
    JsonDocument doc;
    json::write(mBusiness.getCurrent(), doc);
    sendDocument(doc);
}

void HttpServer::handleHistory() {
    ChunkedHistoryWriter writer(mServer);
    mBusiness.getHistory(hoursArg(), writer);
}

void HttpServer::handleStatistics() {
    JsonDocument doc;
    json::write(mBusiness.getStatistics(hoursArg()), doc);
    sendDocument(doc);
}

void HttpServer::handleSensors() {
    JsonDocument doc;
    JsonArray arr = doc["sensors"].to<JsonArray>();
    mBusiness.getSensors([&arr](const dto::SensorDto& s) { json::write(s, arr.add<JsonObject>()); });
    sendDocument(doc);
}

void HttpServer::handleStatus() {
    JsonDocument doc;
    json::write(mBusiness.getStatus(), doc);
    sendDocument(doc);
}

void HttpServer::handleConfig() {
    JsonDocument doc;
    json::write(mBusiness.getConfig(), doc);
    sendDocument(doc);
}

void HttpServer::handleRemoteGet() {
    JsonDocument doc;
    JsonArray arr = doc["devices"].to<JsonArray>();
    mBusiness.getRemote([&arr](const dto::RemoteDeviceDto& d) { json::write(d, arr.add<JsonObject>()); });
    sendDocument(doc);
}

// Payload format: see README ("Remote sensors").
void HttpServer::handleRemotePost() {
    if (!checkApiKey()) return;
    if (!mServer.hasArg("plain")) {
        sendError(400, "empty body: send a JSON payload");
        return;
    }
    const String& body = mServer.arg("plain");
    if (body.length() > kMaxRemoteBody) {
        sendError(413, "payload too large (max 2048 bytes)");
        return;
    }

    JsonDocument payload; // the request DTO points into it
    dto::RemotePostRequestDto request;
    const char* error = "";
    if (!json::readRemotePost(body.c_str(), body.length(), payload, request, error)) {
        sendError(400, error);
        return;
    }

    const dto::RemotePostResultDto result = mBusiness.postRemote(request);
    int code = 200;
    switch (result.status) {
        case dto::RemotePostStatus::Ok: code = 200; break;
        case dto::RemotePostStatus::Full: code = 507; break;
        default: code = 400; break;
    }
    JsonDocument doc;
    json::write(result, doc);
    sendDocument(doc, code);
}

void HttpServer::handlePromotionsGet() {
    JsonDocument doc;
    JsonArray arr = doc["promotions"].to<JsonArray>();
    mBusiness.getPromotions([&arr](const dto::PromotionDto& p) { json::write(p, arr.add<JsonObject>()); });
    sendDocument(doc);
}

void HttpServer::handlePromotionsPost() {
    if (!mServer.hasArg("plain")) {
        sendError(400, "empty body: send {\"metric\":..,\"device\":..}");
        return;
    }
    const String& body = mServer.arg("plain");
    if (body.length() > 256) {
        sendError(413, "payload too large");
        return;
    }
    JsonDocument payload; // the request DTO points into it
    dto::PromotionRequestDto request;
    const char* error = "";
    if (!json::readPromotion(body.c_str(), body.length(), payload, request, error)) {
        sendError(400, error);
        return;
    }
    sendPromotionResult(mBusiness.promote(request));
}

void HttpServer::handlePromotionsDelete() {
    const String metric = mServer.arg("metric");
    sendPromotionResult(mBusiness.demote(metric.c_str()));
}

void HttpServer::sendPromotionResult(const dto::PromotionResultDto& result) {
    int code = 400;
    switch (result.status) {
        case dto::PromotionStatus::Ok: code = 200; break;
        case dto::PromotionStatus::Invalid: code = 400; break;
        case dto::PromotionStatus::NotFound: code = 404; break;
        case dto::PromotionStatus::NotTagged: code = 409; break;
        case dto::PromotionStatus::StoreFailed: code = 500; break;
    }
    JsonDocument doc;
    json::write(result, doc);
    sendDocument(doc, code);
}

void HttpServer::handleNotFound() {
    if (mServer.uri().startsWith("/api/")) {
        sendError(404, "not found");
    } else {
        mServer.send(404, "text/plain", "Not Found");
    }
}

} // namespace airmonitor::server
