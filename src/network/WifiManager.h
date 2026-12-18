#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <stdint.h>

namespace airmonitor {

class LoggingService;

// WifiManager: station-mode Wi-Fi with automatic reconnection, fallback
// access point and mDNS.
//
// Everything is non-blocking: losing Wi-Fi never stops sensor acquisition.
// If the station cannot connect within `apFallbackAfterMs`, an access point
// "<hostname>-setup" is started (dashboard at http://192.168.4.1) and kept
// until the station connects again.
//
// Standalone mode (beginStandalone): access point only, the device creates
// its own network and is used without a router. A DNS server answers every
// name with the device address, so http://<hostname>.local or any other name
// opens the dashboard, and requests to the Internet (CDN) fail at once
// instead of hanging until their timeout.
class WifiManager {
  public:
    explicit WifiManager(LoggingService& log);

    void begin(const char* hostname, const char* ssid, const char* password,
               const char* apPassword, uint32_t apFallbackAfterMs, bool useMdns);

    // Standalone: creates the network `ssid` (password >= 8 chars).
    void beginStandalone(const char* hostname, const char* ssid, const char* password, bool useMdns);
    bool isStandalone() const { return mStandalone; }

    // Call every loop iteration.
    void update(uint32_t nowMs);

    bool isConnected() const;

    // Changes the fallback access point delay (UINT32_MAX = never).
    void setApFallbackAfterMs(uint32_t ms) { mApFallbackAfterMs = ms; }
    bool isApActive() const { return mApActive; }
    bool mdnsActive() const { return mMdnsStarted; }

    // Station IP if connected, otherwise AP IP if active, otherwise "".
    String ipAddress() const;

    // Signal strength in dBm, or 0 when not connected.
    int32_t rssi() const;

  private:
    void startAp();
    void stopAp();

    LoggingService& mLog;
    const char* mHostname = "";
    const char* mApPassword = "";
    uint32_t mApFallbackAfterMs = 30000;
    bool mUseMdns = false;
    bool mHasCredentials = false;

    bool mWasConnected = false;
    bool mApActive = false;
    bool mMdnsStarted = false;
    uint32_t mDisconnectedSinceMs = 0;

    bool mStandalone = false;
    DNSServer mDns; // standalone only
};

} // namespace airmonitor
