#pragma once

#include <ESP8266WebServer.h>
#include <stdint.h>

#include "AppConfig.h"

namespace airmonitor {

class ApiLayer;
class HistoryService;
class RemoteSensorRegistry;
class SensorManager;
class TimeService;
class WifiManager;

// HttpServer: serves the dashboard from LittleFS and exposes the REST API.
//
//   GET /                      -> data/index.html
//   GET /css/*, /js/*          -> static files from LittleFS
//   GET /api/v1/current        -> raw + derived metrics and warnings
//   GET /api/v1/history?hours= -> stored samples (streamed, chunked)
//   GET /api/v1/statistics?hours= -> min/max/mean per metric
//   GET /api/v1/sensors        -> registered sensors and their state
//   GET /api/v1/status         -> device diagnostics
//   GET /api/v1/config         -> public configuration
//   POST /api/v1/remote        -> values pushed by a remote sensor device
//   GET /api/v1/remote         -> latest values of all remote devices
//
// Uses the ESP8266 core's built-in ESP8266WebServer. Bound to the local
// network only, no authentication: do not expose it to the Internet.
class HttpServer {
  public:
    HttpServer(uint16_t port, const AppConfig& config, ApiLayer& api, HistoryService& history,
               SensorManager& sensors, RemoteSensorRegistry& remote, WifiManager& wifi,
               TimeService& time);

    void begin();
    void handleClient();

    bool fsMounted() const { return mFsMounted; }
    void setFsMounted(bool mounted) { mFsMounted = mounted; }

  private:
    void handleIndex();
    void handleApiCurrent();
    void handleApiHistory();
    void handleApiStatistics();
    void handleApiSensors();
    void handleApiStatus();
    void handleApiConfig();
    void handleApiRemotePost();
    void handleApiRemoteGet();
    void sendError(int code, const char* message);
    void handleNotFound();

    uint32_t hoursArg();
    void sendJson(const String& body, int code = 200);

    ESP8266WebServer mServer;
    const AppConfig& mConfig;
    ApiLayer& mApi;
    HistoryService& mHistory;
    SensorManager& mSensors;
    RemoteSensorRegistry& mRemote;
    WifiManager& mWifi;
    TimeService& mTime;
    bool mFsMounted = false;
};

} // namespace airmonitor
