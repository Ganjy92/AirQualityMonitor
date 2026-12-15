#pragma once

// Secrets.example.h
//
// Copy this file to Secrets.h (same folder) and fill in the real values.
// AppConfig.h automatically uses Secrets.h when it exists, otherwise it
// falls back to these placeholders (the device then starts its own access
// point "<hostname>-setup").
//
// Secrets.h is excluded from version control (see .gitignore).
// Do NOT commit Secrets.h. Commit Secrets.example.h only.

// Optional: key required by POST /api/v1/remote in the X-Api-Key header.
// Leave it commented out to accept posts from any device on the LAN.
// #define AIRMONITOR_REMOTE_API_KEY "change-me-to-a-long-random-string"

namespace airmonitor {
namespace secrets {

constexpr const char* kWifiSsid = "YOUR_WIFI_SSID";
constexpr const char* kWifiPassword = "YOUR_WIFI_PASSWORD";
constexpr const char* kApPassword = "airmonitor"; // min. 8 characters
constexpr const char* kNtpServer = "pool.ntp.org";
constexpr const char* kDeviceName = "AirMonitor";
constexpr const char* kHostname = "airmonitor";

} // namespace secrets
} // namespace airmonitor
