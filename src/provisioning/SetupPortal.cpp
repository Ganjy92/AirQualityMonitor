#include "SetupPortal.h"

#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <string.h>

#include "platform/LoggingService.h"
#include "provisioning/CredentialStore.h"
#include "provisioning/CredentialsJson.h"
#include "provisioning/SetupPage.h"

namespace airmonitor::provisioning {

namespace {

constexpr size_t kMaxBody = 1024;
constexpr size_t kMaxNetworks = 25;

} // namespace

SetupPortal::SetupPortal(const Options& options, CredentialStore& store, LoggingService& log)
    : mOptions(options), mStore(store), mLog(log), mServer(80) {}

void SetupPortal::begin() {
    snprintf(mApName, sizeof(mApName), "%s-setup", mOptions.defaultHostname);

    WiFi.persistent(false); // the SDK must not keep its own copy of the credentials
    // AP + station: the station is needed only for the network scan, it
    // never connects, so the access point keeps its channel.
    WiFi.mode(WIFI_AP_STA);
    WiFi.disconnect(); // drop an SDK auto-connect with credentials of an older firmware
    WiFi.setAutoReconnect(false);
    WiFi.hostname(mOptions.defaultHostname);

    const bool secured = mOptions.apPassword != nullptr && strlen(mOptions.apPassword) >= 8;
    if (!(secured ? WiFi.softAP(mApName, mOptions.apPassword) : WiFi.softAP(mApName))) {
        mLog.error("Setup: avvio access point fallito");
    }
    const IPAddress apIp = WiFi.softAPIP();

    // Captive portal: every DNS name resolves to the access point.
    mDns.setErrorReplyCode(DNSReplyCode::NoError);
    mDns.start(53, "*", apIp);

    if (MDNS.begin(mOptions.defaultHostname)) {
        MDNS.addService("http", "tcp", 80);
    }

    mServer.on("/login", HTTP_GET, [this]() { handleLogin(); });
    mServer.on("/", HTTP_GET, [this]() {
        mServer.sendHeader("Location", "/login");
        mServer.send(302, "text/plain", "");
    });
    mServer.on("/api/v1/setup/info", HTTP_GET, [this]() { handleInfo(); });
    mServer.on("/api/v1/setup/networks", HTTP_GET, [this]() { handleNetworks(); });
    mServer.on("/api/v1/setup/save", HTTP_POST, [this]() { handleSave(); });
    mServer.onNotFound([this]() { handleNotFound(); });
    mServer.begin();

    WiFi.scanNetworks(true); // ready when the page asks for it

    if (mOptions.previous != nullptr && mOptions.previous->lastError[0] != '\0') {
        mLog.warn("Setup: la connessione a '%s' non e' riuscita (%s)", mOptions.previous->ssid,
                  mOptions.previous->lastError);
    }
    mLog.warn("MODALITA' CONFIGURAZIONE: collegati alla rete '%s'%s e apri http://%s/login "
              "(o http://%s.local/login)",
              mApName, secured ? " (password: kApPassword in Secrets.h)" : "", apIp.toString().c_str(),
              mOptions.defaultHostname);
}

void SetupPortal::update(uint32_t nowMs) {
    mDns.processNextRequest();
    mServer.handleClient();
    MDNS.update();

    if (mSaved && (int32_t)(nowMs - mRestartAtMs) >= 0) {
        mLog.info("Setup: riavvio per collegarsi alla rete");
        delay(100);
        ESP.restart();
    }
}

// ---------------------------------------------------------------- routes

void SetupPortal::sendJson(const String& body, int code) {
    mServer.sendHeader("Cache-Control", "no-store");
    mServer.send(code, "application/json", body);
}

void SetupPortal::sendError(int code, const char* message, const char* field) {
    JsonDocument doc;
    doc["error"] = message;
    if (field != nullptr) doc["field"] = field;
    String body;
    serializeJson(doc, body);
    sendJson(body, code);
}

void SetupPortal::handleLogin() {
    mServer.sendHeader("Cache-Control", "no-store");
    mServer.send_P(200, "text/html; charset=utf-8", kSetupPage);
}

void SetupPortal::handleInfo() {
    JsonDocument doc;
    const Credentials* p = mOptions.previous;
    doc["apName"] = mApName;
    doc["hostname"] = p != nullptr ? p->hostname : mOptions.defaultHostname;
    doc["deviceName"] = p != nullptr ? p->deviceName : mOptions.defaultDeviceName;
    // Standalone network name proposed by the page.
    doc["defaultApSsid"] = mOptions.defaultDeviceName;
    if (p != nullptr) {
        // Never the Wi-Fi password: it has to be typed again.
        doc["ssid"] = p->ssid;
        doc["apiKey"] = p->apiKey;
        doc["lastError"] = p->lastError;
    }
    String body;
    serializeJson(doc, body);
    sendJson(body);
}

void SetupPortal::handleNetworks() {
    const int n = WiFi.scanComplete();
    const bool refresh = mServer.hasArg("refresh");

    if (n == WIFI_SCAN_RUNNING) {
        sendJson("{\"scanning\":true}");
        return;
    }
    if (n < 0 || refresh) {
        WiFi.scanDelete();
        WiFi.scanNetworks(true);
        sendJson("{\"scanning\":true}");
        return;
    }

    JsonDocument doc;
    JsonArray arr = doc["networks"].to<JsonArray>();
    for (int i = 0; i < n && arr.size() < kMaxNetworks; ++i) {
        const String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue; // hidden network
        bool duplicate = false;
        for (int j = 0; j < n; ++j) {
            // Same name on several access points: keep the strongest only.
            if (j != i && WiFi.SSID(j) == ssid &&
                (WiFi.RSSI(j) > WiFi.RSSI(i) || (WiFi.RSSI(j) == WiFi.RSSI(i) && j < i))) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        JsonObject o = arr.add<JsonObject>();
        o["ssid"] = ssid;
        o["rssi"] = WiFi.RSSI(i);
        o["secure"] = WiFi.encryptionType(i) != ENC_TYPE_NONE;
    }
    String body;
    serializeJson(doc, body);
    sendJson(body);
}

void SetupPortal::handleSave() {
    if (mSaved) {
        sendJson("{\"state\":\"saved\"}");
        return;
    }
    if (!mServer.hasArg("plain") || mServer.arg("plain").length() > kMaxBody) {
        sendError(400, "richiesta non valida");
        return;
    }
    const String& body = mServer.arg("plain");

    Credentials c;
    const char* field = nullptr;
    const char* error = "";
    if (!json::read(body.c_str(), body.length(), c, error) || !validate(c, field, error)) {
        sendError(400, error, field);
        return;
    }
    // Station: confirmed by the first connection. AccessPoint: nothing to
    // verify, the device creates the network itself.
    const bool standalone = c.mode == Credentials::Mode::AccessPoint;
    c.status = standalone ? Credentials::Status::Confirmed : Credentials::Status::Pending;
    c.lastError[0] = '\0';
    if (!mStore.save(c)) {
        sendError(500, "salvataggio in flash fallito: riprova");
        return;
    }
    memset(c.password, 0, sizeof(c.password));

    if (standalone) {
        mLog.info("Setup: modalita' autonoma, rete '%s' salvata, riavvio", c.ssid);
    } else {
        mLog.info("Setup: credenziali per '%s' salvate, riavvio", c.ssid);
    }
    mSaved = true;
    mRestartAtMs = millis() + mOptions.restartDelayMs;
    sendJson("{\"state\":\"saved\"}");
}

void SetupPortal::handleNotFound() {
    if (mServer.uri().startsWith("/api/")) {
        sendError(404, "not found");
        return;
    }
    // Captive portal: any other page (including the connectivity checks of
    // phones and laptops) goes to the setup page.
    mServer.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/login");
    mServer.send(302, "text/plain", "");
}

} // namespace airmonitor::provisioning
