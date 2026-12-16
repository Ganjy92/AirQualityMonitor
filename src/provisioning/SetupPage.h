#pragma once

#include <pgmspace.h>

namespace airmonitor::provisioning {

// The /login page (HTML + CSS + JS in one string, in flash). Embedded in
// the firmware so the setup works even without the LittleFS image.
extern const char kSetupPage[] PROGMEM;

} // namespace airmonitor::provisioning
