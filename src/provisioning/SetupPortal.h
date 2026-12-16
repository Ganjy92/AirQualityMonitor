#pragma once

#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include <stdint.h>

#include "provisioning/Credentials.h"

namespace airmonitor {
class LoggingService;
}

namespace airmonitor::provisioning {

class CredentialStore;

// SetupPortal: first-boot configuration, active only while no credentials
// are stored (normal operation never exposes it).
//
//  - starts the access point "<hostname>-setup" (192.168.4.1)
//  - captive portal: a DNS server answers every name with 192.168.4.1 and
//    unknown URLs redirect to /login, so phones open the page by themselves;
//    mDNS also answers http://<hostname>.local
//  - /login: form with the Wi-Fi networks found by a scan
//  - POST /api/v1/setup/connect: tries the station connection with the
//    entered credentials while the access point stays up; only when it
//    succeeds the credentials are saved, then the device restarts in normal
//    mode. On failure the reason is shown and nothing is saved.
//
// API (JSON):
//   GET  /api/v1/setup/info                defaults for the form
//   GET  /api/v1/setup/networks[?refresh=1] Wi-Fi scan (async: {"scanning":true})
//   POST /api/v1/setup/connect             body: see CredentialsJson.h
//   GET  /api/v1/setup/status              {"state":"idle|testing|saved|failed",...}
class SetupPortal {
  public:
    struct Options {
        const char* defaultHostname = "airmonitor";
        const char* defaultDeviceName = "AirMonitor";
        const char* apPassword = ""; // >= 8 chars, otherwise open access point
        uint32_t connectTimeoutMs = 20000;
        uint32_t restartDelayMs = 4000; // after saving, lets the page read the result
    };

    SetupPortal(const Options& options, CredentialStore& store, LoggingService& log);

    void begin();

    // Call every loop. Restarts the device after a successful save.
    void update(uint32_t nowMs);

  private:
    enum class State : uint8_t { Idle, Testing, Saved, Failed };

    void handleLogin();
    void handleInfo();
    void handleNetworks();
    void handleConnect();
    void handleStatus();
    void handleNotFound();

    void updateTest(uint32_t nowMs);
    void fail(const char* reason);
    void sendJson(const String& body, int code = 200);
    void sendError(int code, const char* message, const char* field = nullptr);

    Options mOptions;
    CredentialStore& mStore;
    LoggingService& mLog;
    ESP8266WebServer mServer;
    DNSServer mDns;
    char mApName[40] = {0};

    State mState = State::Idle;
    Credentials mPending;
    uint32_t mTestStartMs = 0;
    uint32_t mRestartAtMs = 0;
    char mError[96] = {0};
    char mIp[16] = {0};
};

} // namespace airmonitor::provisioning
