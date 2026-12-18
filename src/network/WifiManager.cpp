#include "WifiManager.h"

#include "AppConfig.h" // defines USE_MDNS if not set by build flags
#include "platform/LoggingService.h"

#include <ESP8266WiFi.h>
#if USE_MDNS
#include <ESP8266mDNS.h>
#endif
#include <string.h>

namespace airmonitor {

WifiManager::WifiManager(LoggingService& log) : mLog(log) {}

void WifiManager::begin(const char* hostname, const char* ssid, const char* password,
                        const char* apPassword, uint32_t apFallbackAfterMs, bool useMdns) {
    mHostname = hostname;
    mApPassword = apPassword;
    mApFallbackAfterMs = apFallbackAfterMs;
    mUseMdns = useMdns;
    mHasCredentials = ssid != nullptr && ssid[0] != '\0';
    mDisconnectedSinceMs = millis();

    WiFi.persistent(false); // do not wear the flash with credentials
    WiFi.mode(WIFI_STA);
    WiFi.hostname(hostname);
    WiFi.setAutoReconnect(true);

    if (mHasCredentials) {
        mLog.info("Wi-Fi: connessione a '%s'...", ssid);
        WiFi.begin(ssid, password);
    } else {
        mLog.warn("Wi-Fi: credenziali non configurate");
        startAp();
    }
}

void WifiManager::beginStandalone(const char* hostname, const char* ssid, const char* password,
                                  bool useMdns) {
    mHostname = hostname;
    mUseMdns = useMdns;
    mStandalone = true;

    WiFi.persistent(false);
    WiFi.disconnect(); // drop an SDK auto-connect of an older firmware
    WiFi.setAutoReconnect(false);
    WiFi.mode(WIFI_AP);
    WiFi.hostname(hostname);

    mApActive = WiFi.softAP(ssid, password);
    if (!mApActive) {
        mLog.error("Modalita' autonoma: avvio access point '%s' fallito", ssid);
        return;
    }
    const IPAddress ip = WiFi.softAPIP();

    // Every name resolves to the device (no Internet on this network).
    mDns.setErrorReplyCode(DNSReplyCode::NoError);
    mDns.start(53, "*", ip);

#if USE_MDNS
    if (mUseMdns && MDNS.begin(mHostname)) {
        MDNS.addService("http", "tcp", 80);
        mMdnsStarted = true;
    }
#endif
    mLog.info("MODALITA' AUTONOMA: collegati alla rete '%s' e apri http://%s (o http://%s.local)", ssid,
              ip.toString().c_str(), mHostname);
}

bool WifiManager::isConnected() const { return WiFi.status() == WL_CONNECTED; }

void WifiManager::update(uint32_t nowMs) {
    if (mStandalone) {
        mDns.processNextRequest();
#if USE_MDNS
        if (mMdnsStarted) {
            MDNS.update();
        }
#endif
        return;
    }

    const bool connected = isConnected();

    if (connected && !mWasConnected) {
        mWasConnected = true;
        mLog.info("Wi-Fi connesso: IP %s, RSSI %d dBm", WiFi.localIP().toString().c_str(),
                  (int)WiFi.RSSI());
        if (mApActive) {
            stopAp();
        }
#if USE_MDNS
        if (mUseMdns && !mMdnsStarted) {
            if (MDNS.begin(mHostname)) {
                MDNS.addService("http", "tcp", 80);
                mMdnsStarted = true;
                mLog.info("mDNS attivo: http://%s.local", mHostname);
            } else {
                mLog.error("mDNS: avvio fallito");
            }
        }
#endif
    } else if (!connected && mWasConnected) {
        mWasConnected = false;
        mDisconnectedSinceMs = nowMs;
        mLog.warn("Wi-Fi disconnesso, riconnessione automatica in corso");
    }

    if (!connected && !mApActive && (uint32_t)(nowMs - mDisconnectedSinceMs) >= mApFallbackAfterMs) {
        startAp();
    }

#if USE_MDNS
    if (mMdnsStarted) {
        MDNS.update();
    }
#endif
}

void WifiManager::startAp() {
    char apName[33];
    snprintf(apName, sizeof(apName), "%s-setup", mHostname);
    WiFi.mode(WIFI_AP_STA);
    const bool ok = (mApPassword != nullptr && strlen(mApPassword) >= 8)
                        ? WiFi.softAP(apName, mApPassword)
                        : WiFi.softAP(apName);
    mApActive = ok;
    if (ok) {
        mLog.warn("Access point '%s' attivo: http://%s", apName, WiFi.softAPIP().toString().c_str());
    } else {
        mLog.error("Access point: avvio fallito");
    }
}

void WifiManager::stopAp() {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    mApActive = false;
    mLog.info("Access point disattivato");
}

String WifiManager::ipAddress() const {
    if (isConnected()) {
        return WiFi.localIP().toString();
    }
    if (mApActive) {
        return WiFi.softAPIP().toString();
    }
    return String();
}

int32_t WifiManager::rssi() const { return isConnected() ? WiFi.RSSI() : 0; }

} // namespace airmonitor
