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

// Wi-Fi credentials: include/Secrets.h if present (not versioned),
// otherwise the placeholders in Secrets.example.h.
#if defined(__has_include)
#if __has_include("Secrets.h")
#include "Secrets.h"
#else
#include "Secrets.example.h"
#endif
#else
#include "Secrets.example.h"
#endif

// Optional key for POST /api/v1/remote. Define it in Secrets.h, e.g.
//   #define AIRMONITOR_REMOTE_API_KEY "a-long-random-string"
// Empty = no key required (any device on the local network can post).
#ifndef AIRMONITOR_REMOTE_API_KEY
#define AIRMONITOR_REMOTE_API_KEY ""
#endif

namespace airmonitor {

// Centralized, tunable configuration.
//
// All runtime parameters live here so that no magic numbers are scattered
// across the classes.
struct AppConfig {
    // Device identity
    const char* deviceName = secrets::kDeviceName;
    const char* hostname = secrets::kHostname; // http://<hostname>.local
    const char* firmwareVersion = "1.0.0";

    // Wi-Fi (station mode). Fill in Secrets.h with real credentials.
    const char* ssid = secrets::kWifiSsid;
    const char* password = secrets::kWifiPassword;

    // Remote sensors: required value of the X-Api-Key header ("" = none).
    const char* remoteApiKey = AIRMONITOR_REMOTE_API_KEY;

    // Fallback access point, started when the station cannot connect.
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

        // Mold risk: relative humidity above this for `moldPersistenceHours`.
        float moldHumidity = 70.0f;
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
