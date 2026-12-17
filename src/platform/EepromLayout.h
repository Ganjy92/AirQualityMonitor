#pragma once

#include <stddef.h>

namespace airmonitor::platform {

// EepromLayout: how the emulated EEPROM (one flash sector) is shared.
//
// The ESP8266 EEPROM library rewrites the whole sector on every commit()
// but writes back only the first `size` bytes given to EEPROM.begin(size):
// every user must call begin() with kTotalSize, or a commit from one store
// erases the data of the others.
//
//   0     .. 1023  credentials (provisioning::CredentialStore)
//   1024  .. 1279  promoted remote sensors (EepromMetricSourceStore)
//   1280  .. 2047  free
namespace eeprom {

constexpr size_t kTotalSize = 2048;

constexpr size_t kCredentialsOffset = 0;
constexpr size_t kCredentialsSize = 1024;

constexpr size_t kMetricSourcesOffset = kCredentialsOffset + kCredentialsSize;
constexpr size_t kMetricSourcesSize = 256;

static_assert(kMetricSourcesOffset + kMetricSourcesSize <= kTotalSize, "EEPROM layout overflow");
static_assert(kTotalSize <= 4096, "EEPROM is one 4 KB flash sector");

} // namespace eeprom
} // namespace airmonitor::platform
