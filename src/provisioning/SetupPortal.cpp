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
constexpr size_t kMaxNetworks = 20;

const char* stateName(uint8_t s) {
    static const char* const names[] = {"idle", "testing", "saved", "failed"};
    return s < 4 ? names[s] : "idle";
}

} // namespace

SetupPortal::SetupPortal(const Options& options, CredentialStore& store, LoggingService& log)
    : mOptions(options), mStore(store), mLog(log), mServer(80) {}

void SetupPortal::begin() {
    snprintf(mApName, sizeof(mApName), "%s-setup", mOptions.defaultHostname);

    WiFi.persistent(false); // the SDK must not keep its own copy of the credentials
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
    mServer.on("/api/v1/setup/connect", HTTP_POST, [this]() { handleConnect(); });
    mServer.on("/api/v1/setup/status", HTTP_GET, [this]() { handleStatus(); });
    mServer.onNotFound([this]() { handleNotFound(); });
    mServer.begin();

    WiFi.scanNetworks(true); // ready when the page asks for it

    mLog.warn("MODALITA' CONFIGURAZIONE: collegati alla rete '%s'%s e apri http://%s/login "
              "(o http://%s.local/login)",
              mApName, secured ? " (password: kApPassword in Secrets.h)" : "", apIp.toString().c_str(),
              mOptions.defaultHostname);
}

void SetupPortal::update(uint32_t nowMs) {
    mDns.processNextRequest();
    mServer.handleClient();
    MDNS.update();

    if (mState == State::Testing) {
        updateTest(nowMs);
    } else if (mState == State::Saved && (int32_t)(nowMs - mRestartAtMs) >= 0) {
        mLog.info("Setup completato: riavvio");
        delay(100);
        ESP.restart();
    }
}

// ---------------------------------------------------------------- connection test

void SetupPortal::updateTest(uint32_t nowMs) {
    const wl_status_t status = WiFi.status();

    if (status == WL_CONNECTED) {
        strncpy(mIp, WiFi.localIP().toString().c_str(), sizeof(mIp) - 1);
        mLog.info("Setup: connesso a '%s' (IP %s)", mPending.ssid, mIp);
        if (!mStore.save(mPending)) {
            WiFi.disconnect();
            fail("connessione riuscita ma salvataggio in flash fallito: riprova");
            return;
        }
        memset(mPending.password, 0, sizeof(mPending.password));
        mState = State::Saved;
        mRestartAtMs = nowMs + mOptions.restartDelayMs;
        return;
    }

    if (status == WL_WRONG_PASSWORD) {
        fail("password errata");
        return;
    }
    if ((uint32_t)(nowMs - mTestStartMs) < mOptions.connectTimeoutMs) {
        return;
    }
    switch (status) {
        case WL_NO_SSID_AVAIL: fail("rete non trovata: controlla il nome e che sia a 2,4 GHz"); break;
        case WL_CONNECT_FAILED: fail("connessione rifiutata: controlla la password"); break;
        default: fail("nessuna risposta dalla rete entro il tempo limite"); break;
    }
}

void SetupPortal::fail(const char* reason) {
    WiFi.disconnect(); // station only: the access point stays up
    strncpy(mError, reason, sizeof(mError) - 1);
    mError[sizeof(mError) - 1] = '\0';
    memset(mPending.password, 0, sizeof(mPending.password));
    mState = State::Failed;
    mLog.warn("Setup: connessione a '%s' fallita: %s", mPending.ssid, reason);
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
    doc["hostname"] = mOptions.defaultHostname;
    doc["deviceName"] = mOptions.defaultDeviceName;
    doc["apName"] = mApName;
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
        // No results yet, or a new scan asked. Not during the connection
        // test: scanning would disturb it.
        if (mState != State::Testing) {
            WiFi.scanDelete();
            WiFi.scanNetworks(true);
        }
        sendJson("{\"scanning\":true}");
        return;
    }

    JsonDocument doc;
    JsonArray arr = doc["networks"].to<JsonArray>();
    for (int i = 0; i < n && arr.size() < kMaxNetworks; ++i) {
        const String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue; // hidden network
        bool duplicate = false;
        for (int j = 0; j < i; ++j) {
            if (WiFi.SSID(j) == ssid && WiFi.RSSI(j) >= WiFi.RSSI(i)) {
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

void SetupPortal::handleConnect() {
    if (mState == State::Testing || mState == State::Saved) {
        sendError(409, "verifica gia' in corso");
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

    mPending = c;
    mError[0] = '\0';
    mIp[0] = '\0';
    mState = State::Testing;
    mTestStartMs = millis();

    WiFi.scanDelete();
    WiFi.hostname(mPending.hostname);
    WiFi.begin(mPending.ssid, mPending.password[0] != '\0' ? mPending.password : nullptr);
    mLog.info("Setup: verifica della connessione a '%s'...", mPending.ssid);

    sendJson("{\"state\":\"testing\"}", 202);
}

void SetupPortal::handleStatus() {
    JsonDocument doc;
    doc["state"] = stateName((uint8_t)mState);
    if (mState != State::Idle) {
        doc["ssid"] = mPending.ssid;
        doc["hostname"] = mPending.hostname;
    }
    if (mState == State::Saved) doc["ip"] = mIp;
    if (mState == State::Failed) doc["error"] = mError;
    String body;
    serializeJson(doc, body);
    sendJson(body);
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
