#include "CredentialsJson.h"

#include <ArduinoJson.h>
#include <string.h>

namespace airmonitor::provisioning::json {

namespace {

const char* statusName(Credentials::Status s) {
    switch (s) {
        case Credentials::Status::Pending: return "pending";
        case Credentials::Status::Failed: return "failed";
        default: return "ok";
    }
}

// Missing or unknown = Confirmed: credentials saved by older firmware
// (without the field) had been verified before saving.
Credentials::Status parseStatus(const char* s) {
    if (s != nullptr && strcmp(s, "pending") == 0) return Credentials::Status::Pending;
    if (s != nullptr && strcmp(s, "failed") == 0) return Credentials::Status::Failed;
    return Credentials::Status::Confirmed;
}

// Missing or unknown = Station: credentials saved by older firmware.
Credentials::Mode parseMode(const char* s) {
    if (s != nullptr && strcmp(s, "ap") == 0) return Credentials::Mode::AccessPoint;
    return Credentials::Mode::Station;
}

bool readField(JsonDocument& doc, const char* key, char* dst, size_t size, const char*& error) {
    JsonVariant v = doc[key];
    if (v.isNull()) {
        dst[0] = '\0';
        return true;
    }
    if (!v.is<const char*>()) {
        error = "campo non valido: deve essere una stringa";
        return false;
    }
    if (!copyField(dst, size, v.as<const char*>())) {
        error = "campo troppo lungo";
        return false;
    }
    return true;
}

} // namespace

size_t write(const Credentials& in, char* buf, size_t size) {
    JsonDocument doc;
    doc["v"] = kFormatVersion;
    doc["mode"] = in.mode == Credentials::Mode::AccessPoint ? "ap" : "station";
    doc["ssid"] = in.ssid;
    doc["password"] = in.password;
    doc["hostname"] = in.hostname;
    doc["deviceName"] = in.deviceName;
    doc["apiKey"] = in.apiKey;
    doc["status"] = statusName(in.status);
    if (in.lastError[0] != '\0') doc["error"] = in.lastError;
    if (measureJson(doc) >= size) return 0;
    return serializeJson(doc, buf, size);
}

bool read(const char* text, size_t len, Credentials& out, const char*& error) {
    JsonDocument doc;
    if (deserializeJson(doc, text, len) != DeserializationError::Ok || !doc.is<JsonObject>()) {
        error = "JSON non valido";
        return false;
    }
    Credentials c;
    if (!readField(doc, "ssid", c.ssid, sizeof(c.ssid), error) ||
        !readField(doc, "password", c.password, sizeof(c.password), error) ||
        !readField(doc, "hostname", c.hostname, sizeof(c.hostname), error) ||
        !readField(doc, "deviceName", c.deviceName, sizeof(c.deviceName), error) ||
        !readField(doc, "apiKey", c.apiKey, sizeof(c.apiKey), error) ||
        !readField(doc, "error", c.lastError, sizeof(c.lastError), error)) {
        return false;
    }
    JsonVariant mode = doc["mode"];
    if (!mode.isNull() && !mode.is<const char*>()) {
        error = "campo non valido: deve essere una stringa";
        return false;
    }
    c.mode = parseMode(mode.as<const char*>());
    c.status = parseStatus(doc["status"].as<const char*>());
    out = c;
    return true;
}

} // namespace airmonitor::provisioning::json
