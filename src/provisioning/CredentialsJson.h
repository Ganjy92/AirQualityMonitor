#pragma once

#include <stddef.h>

#include "provisioning/Credentials.h"

namespace airmonitor::provisioning::json {

// JSON <-> Credentials. Same format for the copy kept in flash and for the
// body of POST /api/v1/setup/connect:
//
//   {"v":1,"mode":"station","ssid":"...","password":"...",
//    "hostname":"airmonitor","deviceName":"AirMonitor","apiKey":""}
//
// "mode": "station" (join the network `ssid`) or "ap" (standalone: create
// the network `ssid`); missing = "station".
//
// The stored copy also has "v" (format version, ignored when reading),
// "status" ("ok", "pending", "failed"; missing = "ok") and "error" (why the
// first connection failed). Missing fields read as "". Depends only on ArduinoJson: unit tested on the host.

constexpr int kFormatVersion = 1;

// Returns the length written (without the terminator), 0 if it does not fit.
size_t write(const Credentials& in, char* buf, size_t size);

// Parses the JSON (no validation: call validate() afterwards). A string
// longer than its field fails with `error` set.
bool read(const char* text, size_t len, Credentials& out, const char*& error);

} // namespace airmonitor::provisioning::json
