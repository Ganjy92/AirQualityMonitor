// AirMonitor - ESP8266 (ESP-12E) environmental monitoring station.
//
// Layers:
//   domain::services  API DTOs (the contract)
//   domain::business  IBusiness + business logic and models
//   server            HTTP transport, calls IBusiness
//   sensors, network, platform: infrastructure
//
// Main loop (fully non-blocking):
//   1. poll sensors at their own interval
//   2. rebuild the API snapshot (raw + derived + warnings)
//   3. average readings into the history, one sample per resolution period
//   4. keep Wi-Fi / mDNS alive and serve HTTP requests
//
// Without stored credentials the device starts in setup mode instead: the
// sensors still run, but the network part is the setup page
// (provisioning::SetupPortal). Holding the reset button (FLASH, GPIO0) for
// 5 s erases the credentials and restarts into setup mode.
//
// The setup page offers two modes:
//   - normal (station): joins the home Wi-Fi, NTP time, full dashboard
//   - standalone (access point): the device creates its own network and
//     serves the dashboard there. No Internet: no NTP (history shows the
//     uptime) and no CDN libraries (the dashboard uses its own basic
//     styling and chart).

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#include <time.h>
#include <Wire.h>
#include "AppConfig.h"
#include "domain/business/AirQualityService.h"
#include "domain/business/Business.h"
#include "domain/business/HistoryService.h"
#include "domain/business/RemoteMetricSources.h"
#include "domain/business/RemoteSensorRegistry.h"
#include "domain/business/SnapshotService.h"
#include "network/WifiManager.h"
#include "platform/EepromMetricSourceStore.h"
#include "platform/EspPlatform.h"
#include "platform/LoggingService.h"
#include "platform/TimeService.h"
#include "provisioning/CredentialStore.h"
#include "provisioning/Credentials.h"
#include "provisioning/PendingConnection.h"
#include "provisioning/ResetButton.h"
#include "provisioning/SetupPortal.h"
#include "provisioning/StatusLed.h"
#include "sensors/Bme280.h"
#include "sensors/Ens160.h"
#include "sensors/MockSensor.h"
#include "sensors/SensorManager.h"
#include "server/HttpServer.h"

using namespace airmonitor;
using namespace airmonitor::domain::business;

namespace {

AppConfig& gConfig = AppConfig::instance();

LoggingService gLog(gConfig.logLevel);
TimeService gTime;
SensorManager gSensors(gConfig.defaultSamplingMs, gConfig.staleAfterIntervals);

// Temperatura / umidita' / pressione (BME280, oppure BMP280 senza umidita').
Bme280 gBme;

// Sensore gas (TVOC, eCO2), compensato con i valori del BME280.
Ens160 gEnvSensor;

// Business layer.
HistoryService gHistory(gConfig.historyCapacity()); // 24h @ 5 min = 288 samples
AirQualityService gAirQuality(gConfig.thresholds);
// Values pushed by remote devices via POST /api/v1/remote.
RemoteSensorRegistry gRemote(gConfig.staleAfterIntervals);
// Remote devices promoted to feed the wall metrics (saved in EEPROM).
RemoteMetricSources gSources;
SnapshotService gSnapshot(gSensors, gAirQuality, gRemote, gSources);

// Infrastructure.
WifiManager gWifi(gLog);
EspPlatform gPlatform(gTime, gWifi);
platform::EepromMetricSourceStore gSourceStore(gLog);

// IBusiness implementation, exposed by the HTTP server.
Business gBusiness(gConfig, gSensors, gSnapshot, gHistory, gRemote, gSources, gSourceStore, gPlatform);
server::HttpServer gHttp(80, gConfig, gBusiness);

// Credentials (EEPROM sector), reset button and first-boot setup page.
provisioning::Credentials gCredentials;
provisioning::CredentialStore gCredentialStore(gLog);
provisioning::ResetButton gResetButton(gConfig.resetButtonPin, gConfig.resetHoldMs, gLog);
provisioning::StatusLed gStatusLed(gConfig.statusLedPin, gConfig.statusLedActiveLow);
provisioning::SetupPortal* gPortal = nullptr; // created only in setup mode
// Watches the first connection of credentials just saved from the setup page.
provisioning::PendingConnection gPendingConnection(gConfig.firstConnectTimeoutMs);
bool gCredentialsPending = false;

#if USE_MOCK_SENSOR
// Simulated sensor producing every metric, so the whole dashboard is alive.
MockSensor gMockSensor("mock_env",
                       "temperature,humidity,pressure,co2,tvoc,eco2,pm25,illuminance,mq135,surfaceTemperature",
                       2000);
#endif

uint32_t gLastSnapshotMs = 0;
uint32_t gLastHistoryMs = 0;

// Points the configuration to the stored credentials.
void applyCredentials(const provisioning::Credentials& c) {
    gConfig.ssid = c.ssid;
    gConfig.password = c.password;
    gConfig.hostname = c.hostname;
    gConfig.deviceName = c.deviceName;
    gConfig.remoteApiKey = c.apiKey;
}

bool isStandalone(const provisioning::Credentials& c) {
    return c.mode == provisioning::Credentials::Mode::AccessPoint;
}

// `previous`: the credentials whose first connection failed (form prefill).
void startSetupMode(const provisioning::Credentials* previous) {
    provisioning::SetupPortal::Options options;
    options.defaultHostname = gConfig.hostname;
    options.defaultDeviceName = gConfig.deviceName;
    options.apPassword = gConfig.apPassword;
    options.previous = previous;
    // Heap, only in setup mode: normal operation does not pay its RAM.
    gPortal = new provisioning::SetupPortal(options, gCredentialStore, gLog);
    gPortal->begin();
}

void onSensorError(const char* name, const char* message) {
    gLog.warn("Sensore %s: %s", name, message);
}

// Unix time when NTP is synced, otherwise uptime seconds.
provisioning::PendingConnection::Link linkState() {
    using Link = provisioning::PendingConnection::Link;
    switch (WiFi.status()) {
        case WL_CONNECTED: return Link::Connected;
        case WL_WRONG_PASSWORD: return Link::WrongPassword;
        case WL_NO_SSID_AVAIL: return Link::NoNetwork;
        case WL_CONNECT_FAILED: return Link::Refused;
        default: return Link::Connecting;
    }
}

// First connection of new credentials: confirm them, or go back to the
// setup page (with the reason) when they do not work.
void checkPendingCredentials(uint32_t now) {
    using Result = provisioning::PendingConnection::Result;
    using Status = provisioning::Credentials::Status;
    const Result r = gPendingConnection.update(linkState(), now);
    if (r == Result::Confirmed) {
        gCredentialsPending = false;
        gCredentials.status = Status::Confirmed;
        gCredentialStore.save(gCredentials);
        gWifi.setApFallbackAfterMs(gConfig.apFallbackAfterMs);
        gLog.info("Prima connessione riuscita: credenziali confermate");
    } else if (r == Result::Failed) {
        gCredentials.status = Status::Failed;
        provisioning::copyField(gCredentials.lastError, sizeof(gCredentials.lastError),
                                gPendingConnection.reason());
        gCredentialStore.save(gCredentials);
        gLog.warn("Connessione a '%s' non riuscita (%s): torno alla pagina di configurazione",
                  gCredentials.ssid, gPendingConnection.reason());
        delay(100);
        ESP.restart();
    }
}

uint32_t currentTimestamp() {
    const time_t now = time(nullptr);
    return TimeService::isEpochValid(now) ? (uint32_t)now : gTime.uptimeSeconds();
}

bool registerSensor(ISensor& sensor) {
    if (!sensor.initialize()) {
        gLog.error("Inizializzazione sensore %s fallita: %s", sensor.name(), sensor.lastError());
        return false;
    }
    if (gSensors.add(&sensor)) {
        gLog.info("Sensore registrato: %s (%s)", sensor.name(), sensor.metrics());
        return true;
    }
    gLog.error("Impossibile registrare il sensore %s (limite raggiunto)", sensor.name());
    return false;
}

void scanI2cBus() {

    Serial.println();
    Serial.println(F("=== I2C Scan ==="));

    uint8_t found = 0;

    for (uint8_t address = 1; address < 127; ++address) {

        Wire.beginTransmission(address);
        uint8_t error = Wire.endTransmission();

        if (error == 0) {

            Serial.print(F("I2C device found at 0x"));

            if (address < 16) {
                Serial.print('0');
            }

            Serial.println(address, HEX);

            ++found;
        }
    }

    if (found == 0) {
        Serial.println(F("No I2C devices found"));
    } else {
        Serial.print(F("Total devices: "));
        Serial.println(found);
    }

    Serial.println(F("================"));
    Serial.println();
}

} // namespace

void setup() {
    Serial.begin(115200);
    delay(100);
    Serial.println();

    // I2C (ESP12E / NodeMCU)
    Wire.begin(D2, D1);      // SDA, SCL
    Wire.setClock(100000);
    scanI2cBus();
    
    gTime = TimeService(millis());

    // Credentials first: they give the device name and hostname.
    gResetButton.begin();
    // Setup mode without credentials, or when the first connection of the
    // last saved ones failed.
    const bool hasCredentials = gCredentialStore.load(gCredentials);
    const bool lastAttemptFailed =
        hasCredentials && gCredentials.status == provisioning::Credentials::Status::Failed;
    const bool configured = hasCredentials && !lastAttemptFailed;
    if (configured) {
        applyCredentials(gCredentials);
        gCredentialsPending = !isStandalone(gCredentials) &&
                              gCredentials.status == provisioning::Credentials::Status::Pending;
    }
    gLog.info("Avvio %s v%s", gConfig.deviceName, gConfig.firmwareVersion);
    gSourceStore.load(gSources);

    // Filesystem with the dashboard (upload with "Upload Filesystem Image").
    const bool fsOk = LittleFS.begin();
    if (!fsOk) {
        gLog.error("LittleFS non montato: dashboard non disponibile");
    }
    gHttp.setFsMounted(fsOk);
    gPlatform.setFsMounted(fsOk);

    // Sensors.
    gSensors.setErrorCallback(onSensorError);

    #if USE_MOCK_SENSOR

    gLog.warn("Modalita' MOCK: i dati sono simulati");
    registerSensor(gMockSensor);

    #else

    // Il BME280 va registrato per primo: in ogni ciclo viene letto prima
    // dell'ENS160, che usa i suoi valori per la compensazione.
    if (registerSensor(gBme)) {
        gLog.info("%s su I2C 0x%02X: compensazione ENS160 attiva", gBme.name(), gBme.address());
        gEnvSensor.setEnvironmentSource(&gBme);
    } else {
        gLog.warn("BME280 non disponibile: compensazione ENS160 con AHT21");
    }
    if (registerSensor(gEnvSensor)) {
        gLog.info("ENS160 su I2C 0x%02X", gEnvSensor.address());
    }

    #endif


    if (!configured) {
        // Setup page only (the dashboard comes after setup).
        startSetupMode(lastAttemptFailed ? &gCredentials : nullptr);
    } else if (isStandalone(gCredentials)) {
        // Own network, no router: dashboard at http://192.168.4.1. No NTP
        // (no Internet): the history uses the uptime.
        gWifi.beginStandalone(gConfig.hostname, gCredentials.ssid, gCredentials.password, gConfig.useMdns);
        gHttp.begin();
        gLog.info("Server HTTP avviato sulla porta 80");
    } else {
        // Network (non-blocking: the loop starts immediately). While the new
        // credentials are being tried there is no fallback access point: if
        // they fail the device goes back to the setup page instead.
        gWifi.begin(gConfig.hostname, gConfig.ssid, gConfig.password, gConfig.apPassword,
                    gCredentialsPending ? UINT32_MAX : gConfig.apFallbackAfterMs, gConfig.useMdns);
        if (gCredentialsPending) {
            gPendingConnection.start(millis());
            gLog.info("Prima connessione con le nuove credenziali: %lu s per riuscire",
                      (unsigned long)(gConfig.firstConnectTimeoutMs / 1000u));
        }

#if USE_NTP
        // SNTP runs in the background and re-syncs periodically on its own.
        configTime(gConfig.timezone, gConfig.ntpServer);
#endif

        gHttp.begin();
        gLog.info("Server HTTP avviato sulla porta 80");
    }

    const uint32_t now = millis();
    gLastSnapshotMs = now;
    gLastHistoryMs = now;
}

void loop() {
    const uint32_t now = millis();
    gTime.update(now);

    // 1-2. Poll sensors; refresh the snapshot on new data (or at least every
    //      snapshotIntervalMs, so stale values are detected).
    const uint8_t fresh = gSensors.poll(now);
    if (fresh > 0 || (uint32_t)(now - gLastSnapshotMs) >= gConfig.snapshotIntervalMs) {
        gLastSnapshotMs = now;
        gSnapshot.update(now);
        if (fresh > 0) {
            gHistory.accumulate(gSnapshot.current().raw);
        }
    }

    // 3. One averaged history sample per resolution period.
    if ((uint32_t)(now - gLastHistoryMs) >= gConfig.historyResolutionMs()) {
        gLastHistoryMs = now;
        gHistory.commit(currentTimestamp());
    }

    // 4. Network + HTTP (or the setup page).
    if (gPortal != nullptr) {
        gPortal->update(now);
    } else {
        gWifi.update(now);
        gHttp.handleClient();
        if (gCredentialsPending) {
            checkPendingCredentials(now);
        }
    }

    // 5. Reset button: held for 5 s erases the credentials; the LED blinks
    //    5 times to confirm, then the device restarts once it is released.
    if (gResetButton.update(now)) {
        gLog.warn("Tasto reset tenuto premuto: cancello le credenziali");
        if (gCredentialStore.clear()) {
            gStatusLed.blink(5);
            gLog.warn("Credenziali cancellate: rilascia il tasto, riavvio in modalita' configurazione");
            gResetButton.waitForRelease(10000);
            delay(100);
            ESP.restart();
        }
    }
}
