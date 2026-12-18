#include "Credentials.h"

#include <string.h>

namespace airmonitor::provisioning {

namespace {

bool fail(const char* f, const char* e, const char*& field, const char*& error) {
    field = f;
    error = e;
    return false;
}

bool hasControlChars(const char* s) {
    for (; *s != '\0'; ++s) {
        if ((unsigned char)*s < 0x20 || *s == 0x7F) return true;
    }
    return false;
}

} // namespace

bool copyField(char* dst, size_t size, const char* src) {
    if (size == 0) return false;
    if (src == nullptr) src = "";
    const size_t len = strlen(src);
    const size_t n = len < size - 1 ? len : size - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
    return len < size;
}

bool validate(Credentials& c, const char*& field, const char*& error) {
    // Wi-Fi: the SSID is up to 32 bytes, WPA2 passwords are 8-63 characters.
    // The network the device creates (AccessPoint) is always protected.
    const bool ap = c.mode == Credentials::Mode::AccessPoint;
    const size_t ssidLen = strlen(c.ssid);
    if (ssidLen == 0) {
        return fail("ssid", ap ? "inserisci il nome della rete del dispositivo" : "inserisci il nome della rete Wi-Fi",
                    field, error);
    }
    if (ssidLen > 32) return fail("ssid", "nome della rete troppo lungo (max 32 caratteri)", field, error);
    if (hasControlChars(c.ssid)) return fail("ssid", "il nome della rete contiene caratteri non validi", field, error);

    const size_t pwdLen = strlen(c.password);
    if (ap && pwdLen < 8) {
        return fail("password", "la password della rete del dispositivo deve avere almeno 8 caratteri", field,
                    error);
    }
    if (pwdLen > 0 && pwdLen < 8) {
        return fail("password", "la password Wi-Fi deve avere almeno 8 caratteri (vuota per reti aperte)",
                    field, error);
    }
    if (pwdLen > 63) return fail("password", "password Wi-Fi troppo lunga (max 63 caratteri)", field, error);
    if (hasControlChars(c.password)) return fail("password", "la password contiene caratteri non validi", field, error);

    // Hostname (RFC 1123 label): letters, digits and '-', not at the ends.
    const size_t hostLen = strlen(c.hostname);
    if (hostLen == 0) return fail("hostname", "inserisci l'hostname", field, error);
    if (hostLen > 32) return fail("hostname", "hostname troppo lungo (max 32 caratteri)", field, error);
    for (size_t i = 0; i < hostLen; ++i) {
        char ch = c.hostname[i];
        if (ch >= 'A' && ch <= 'Z') {
            ch = (char)(ch - 'A' + 'a');
            c.hostname[i] = ch;
        }
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
        if (!ok) return fail("hostname", "l'hostname puo' contenere solo lettere, numeri e '-'", field, error);
    }
    if (c.hostname[0] == '-' || c.hostname[hostLen - 1] == '-') {
        return fail("hostname", "l'hostname non puo' iniziare o finire con '-'", field, error);
    }

    // Device name: any text (UTF-8), no control characters.
    const size_t nameLen = strlen(c.deviceName);
    if (nameLen == 0) return fail("deviceName", "inserisci il nome del dispositivo", field, error);
    if (nameLen > 32) return fail("deviceName", "nome dispositivo troppo lungo (max 32 byte)", field, error);
    if (hasControlChars(c.deviceName)) {
        return fail("deviceName", "il nome contiene caratteri non validi", field, error);
    }

    // API key: optional, printable ASCII without spaces (it travels in a header).
    const size_t keyLen = strlen(c.apiKey);
    if (keyLen > 64) return fail("apiKey", "API key troppo lunga (max 64 caratteri)", field, error);
    for (size_t i = 0; i < keyLen; ++i) {
        const unsigned char ch = (unsigned char)c.apiKey[i];
        if (ch <= 0x20 || ch >= 0x7F) {
            return fail("apiKey", "l'API key puo' contenere solo caratteri ASCII stampabili senza spazi", field,
                        error);
        }
    }
    return true;
}

} // namespace airmonitor::provisioning
