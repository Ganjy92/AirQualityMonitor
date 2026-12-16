#pragma once

#include <ArduinoJson.h>
#include <ESP8266WebServer.h>
#include <stdint.h>

#include "AppConfig.h"
#include "domain/business/IBusiness.h"

namespace airmonitor::server {

// HttpServer: HTTP transport only. It serves the dashboard from LittleFS and
// maps every API route to one IBusiness method:
//
//   GET  /                         -> data/index.html
//   GET  /css/*, /js/*             -> static files from LittleFS
//   GET  /api/v1/current           -> IBusiness::getCurrent
//   GET  /api/v1/history?hours=    -> IBusiness::getHistory (streamed, chunked)
//   GET  /api/v1/statistics?hours= -> IBusiness::getStatistics
//   GET  /api/v1/sensors           -> IBusiness::getSensors
//   GET  /api/v1/status            -> IBusiness::getStatus
//   GET  /api/v1/config            -> IBusiness::getConfig
//   GET  /api/v1/remote            -> IBusiness::getRemote
//   POST /api/v1/remote            -> IBusiness::postRemote
//   GET  /api/v1/remote/promotions -> IBusiness::getPromotions
//   POST /api/v1/remote/promotions -> IBusiness::promote
//   DELETE /api/v1/remote/promotions?metric= -> IBusiness::demote
//
// Its own job: routing, query/body/header reading, the optional API key,
// body size limit, HTTP status codes. JSON <-> DTO conversion is in
// JsonMapper; all the domain logic is behind IBusiness.
//
// Bound to the local network only, no TLS: do not expose it to the Internet.
class HttpServer {
  public:
    HttpServer(uint16_t port, const AppConfig& config, domain::business::IBusiness& business);

    void begin();
    void handleClient();

    bool fsMounted() const { return mFsMounted; }
    void setFsMounted(bool mounted) { mFsMounted = mounted; }

  private:
    void handleIndex();
    void handleCurrent();
    void handleHistory();
    void handleStatistics();
    void handleSensors();
    void handleStatus();
    void handleConfig();
    void handleRemoteGet();
    void handleRemotePost();
    void handlePromotionsGet();
    void handlePromotionsPost();
    void handlePromotionsDelete();
    void sendPromotionResult(const domain::services::PromotionResultDto& result);
    void handleNotFound();

    // Value of ?hours= (0 when missing or invalid: the business picks the default).
    uint32_t hoursArg();
    bool checkApiKey();
    void sendDocument(JsonDocument& doc, int code = 200);
    void sendError(int code, const char* message);

    ESP8266WebServer mServer;
    const AppConfig& mConfig;
    domain::business::IBusiness& mBusiness;
    bool mFsMounted = false;
};

} // namespace airmonitor::server
