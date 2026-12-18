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

// SetupPortal: first-boot configuration, active only while no working
// credentials are stored (normal operation never exposes it).
//
//  - starts the access point "<hostname>-setup" (192.168.4.1)
//  - captive portal: a DNS server answers every name with 192.168.4.1 and
//    unknown URLs redirect to /login, so phones open the page by themselves;
//    mDNS also answers http://<hostname>.local
//  - /login: choice of the mode, then the form
//      * normal (station): the list of the Wi-Fi networks found by a scan
//      * standalone (access point): name and password of the network the
//        device will create, with the dashboard on it (no Internet)
//  - POST /api/v1/setup/save: validates and saves the credentials, then the
//    device restarts. Station credentials are saved as "pending" and tried:
//    if the first connection fails, the device comes back here with the
//    values entered and the reason (see PendingConnection). Standalone
//    settings need no check and are saved as confirmed.
//
// There is no connection test from here: when the station joins the
// router, the access point moves to the router's channel and the phone
// drops off, so the result could not reach the page anyway.
//
// API (JSON):
//   GET  /api/v1/setup/info                 defaults / previous values, last error
//   GET  /api/v1/setup/networks[?refresh=1] Wi-Fi scan (async: {"scanning":true})
//   POST /api/v1/setup/save                 body: see CredentialsJson.h
class SetupPortal {
  public:
    struct Options {
        const char* defaultHostname = "airmonitor";
        const char* defaultDeviceName = "AirMonitor";
        const char* apPassword = ""; // >= 8 chars, otherwise open access point
        uint32_t restartDelayMs = 3000; // after saving, lets the page show the result
        // Values of a failed attempt, to fill in the form (the Wi-Fi password
        // is never sent back to the page). nullptr on first boot.
        const Credentials* previous = nullptr;
    };

    SetupPortal(const Options& options, CredentialStore& store, LoggingService& log);

    void begin();

    // Call every loop. Restarts the device after a save.
    void update(uint32_t nowMs);

  private:
    void handleLogin();
    void handleInfo();
    void handleNetworks();
    void handleSave();
    void handleNotFound();

    void sendJson(const String& body, int code = 200);
    void sendError(int code, const char* message, const char* field = nullptr);

    Options mOptions;
    CredentialStore& mStore;
    LoggingService& mLog;
    ESP8266WebServer mServer;
    DNSServer mDns;
    char mApName[40] = {0};

    bool mSaved = false;
    uint32_t mRestartAtMs = 0;
};

} // namespace airmonitor::provisioning
