#pragma once

#include <stdint.h>

// Feature switches (set them in platformio.ini build_flags).
#ifndef USE_MOCK_SENSOR
#define USE_MOCK_SENSOR 0
#endif
#ifndef USE_MDNS
#define USE_MDNS 1
#endif
#ifndef USE_NTP
#define USE_NTP 1
#endif

// Build-time secrets (access point password, NTP server): include/Secrets.h
// if present (not versioned), otherwise the defaults in Secrets.example.h.
// The Wi-Fi credentials are NOT here: they are entered on the setup page
// (http://<hostname>.local/login) and kept in flash (provisioning/).
#if defined(__has_include)
#if __has_include("Secrets.h")
#include "Secrets.h"
#else
#include "Secrets.example.h"
#endif
#else
#include "Secrets.example.h"
#endif

namespace airmonitor {

// Centralized, tunable configuration.
//
// All runtime parameters live here so that no magic numbers are scattered
// across the classes.
struct AppConfig {
    const char* firmwareVersion = "1.0.0";

    // Set at boot from the stored credentials (setup page). The values here
    // are the defaults proposed by the setup page.
    const char* deviceName = "AirMonitor";
    const char* hostname = "airmonitor"; // http://<hostname>.local
    const char* ssid = "";
    const char* password = "";
    const char* remoteApiKey = ""; // required X-Api-Key for POST /api/v1/remote, "" = none

    // Credentials reset: hold this button for resetHoldMs while the device
    // runs to erase the credentials and restart into the setup page.
    // GPIO0 = the FLASH button of NodeMCU / Wemos boards (D3). Button to GND,
    // internal pull-up. Do not hold it at power-on (flash bootloader).
    uint8_t resetButtonPin = 0;
    uint32_t resetHoldMs = 5000;

    // On-board LED: blinks 5 times to confirm the credentials reset.
    // GPIO2 = the LED of the ESP-12 / ESP-WROOM-02 module, on when LOW.
    uint8_t statusLedPin = 2;
    bool statusLedActiveLow = true;

    // New credentials from the setup page must connect within this time,
    // otherwise the device goes back to the setup page with the reason.
    // Credentials that already worked once are never discarded.
    uint32_t firstConnectTimeoutMs = 30000;

    // Access point "<hostname>-setup": setup page on first boot, dashboard
    // when the configured network cannot be reached.
    const char* apPassword = secrets::kApPassword; // >= 8 chars
    uint32_t apFallbackAfterMs = 30000;

    // NTP + POSIX timezone (Europe/Rome).
    const char* ntpServer = secrets::kNtpServer;
    const char* timezone = "CET-1CEST,M3.5.0,M10.5.0/3";

    // mDNS: the device advertises as http://<hostname>.local
    bool useMdns = USE_MDNS != 0;

    // Logging verbosity.
    enum class LogLevel : uint8_t { Debug = 0, Info = 1, Warning = 2, Error = 3 };
    LogLevel logLevel = LogLevel::Info;

    // Dashboard refresh interval (ms), exposed via /api/v1/config.
    uint32_t dashboardRefreshMs = 5000;

    // Default sampling interval for sensors that do not declare one (ms).
    uint32_t defaultSamplingMs = 5000;

    // A sensor value older than this many sampling intervals is "stale".
    uint8_t staleAfterIntervals = 3;

    // How often the API snapshot is refreshed even without new readings (ms).
    uint32_t snapshotIntervalMs = 1000;

    // History: 24h of data at 5-minute resolution => 288 samples.
    uint32_t historyHours = 24;
    uint32_t historyResolutionMinutes = 5;

    uint32_t historyCapacity() const { return historyHours * 60u / historyResolutionMinutes; }
    uint32_t historyResolutionMs() const { return historyResolutionMinutes * 60000u; }

    // Thresholds for derived environmental indicators.
    struct Thresholds {
        // Relative humidity (%)
        float highHumidity = 70.0f;
        float veryHighHumidity = 80.0f;
        float lowHumidity = 30.0f;

        // Comfortable temperature range (°C)
        float comfortLow = 18.0f;
        float comfortHigh = 26.0f;

        // Mold risk: relative humidity above the threshold for
        // `moldPersistenceHours`. With wall data (a promoted surface
        // temperature or surface humidity sensor) the humidity at the wall
        // surface is used, against `moldSurfaceHumidity` (building practice:
        // mold grows when the surface stays above ~80%); otherwise the room
        // air humidity, against `moldHumidity`.
        float moldHumidity = 70.0f;
        float moldSurfaceHumidity = 80.0f;
        float moldPersistenceHours = 6.0f;

        // Condensation risk: surface temperature closer than this to the
        // dew point (°C).
        float condensationMargin = 2.0f;

        // Ventilation: CO2 (ppm).
        float ventilationGood = 800.0f;
        float ventilationPoor = 1000.0f;

        // PM2.5 (µg/m³), EU annual limit.
        float pm25High = 25.0f;
    } thresholds;

    // Access the global configuration instance.
    static AppConfig& instance() {
        static AppConfig gConfig;
        return gConfig;
    }
};

} // namespace airmonitor
