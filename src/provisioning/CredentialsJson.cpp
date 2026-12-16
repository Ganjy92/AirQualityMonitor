#include "CredentialsJson.h"

#include <ArduinoJson.h>

namespace airmonitor::provisioning::json {

namespace {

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
    doc["ssid"] = in.ssid;
    doc["password"] = in.password;
    doc["hostname"] = in.hostname;
    doc["deviceName"] = in.deviceName;
    doc["apiKey"] = in.apiKey;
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
        !readField(doc, "apiKey", c.apiKey, sizeof(c.apiKey), error)) {
        return false;
    }
    out = c;
    return true;
}

} // namespace airmonitor::provisioning::json
