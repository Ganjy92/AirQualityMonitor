#pragma once

#include <stddef.h>
#include <stdint.h>

namespace airmonitor::provisioning {

// Credentials: the device settings entered on the setup page (/login) and
// kept in flash by CredentialStore.
//
// Plain C++ (no Arduino): validated and serialized on the host in the unit
// tests. Fixed-size buffers, no heap.
struct Credentials {
    // Confirmed: connected at least once. Pending: just saved from the setup
    // page, never connected yet. Failed: the first connection did not work,
    // the setup page comes back (with `lastError`).
    enum class Status : uint8_t { Confirmed = 0, Pending = 1, Failed = 2 };

    // Station: joins the Wi-Fi network `ssid` (the usual mode).
    // AccessPoint: standalone, the device creates its own network `ssid`
    // and serves the dashboard there (no Internet: no NTP, no CDN).
    enum class Mode : uint8_t { Station = 0, AccessPoint = 1 };

    Mode mode = Mode::Station;
    char ssid[33] = {0};       // Station: network to join. AccessPoint: network to create. 1-32 bytes
    char password[64] = {0};   // Station: "" (open network) or 8-63 chars. AccessPoint: 8-63 chars
    char hostname[33] = {0};   // mDNS name: http://<hostname>.local
    char deviceName[33] = {0}; // name shown on the dashboard
    char apiKey[65] = {0};     // X-Api-Key for POST /api/v1/remote, "" = none

    Status status = Status::Confirmed;
    char lastError[64] = {0}; // why the first connection failed (status Failed)
};

// Checks every field and normalizes the hostname to lowercase.
// On failure `error` points to a static message (in Italian, shown on the
// setup page) and `field` to the name of the wrong field.
bool validate(Credentials& c, const char*& field, const char*& error);

// Safe bounded copy (always null-terminated). Returns false if `src` did not fit.
bool copyField(char* dst, size_t size, const char* src);

} // namespace airmonitor::provisioning
