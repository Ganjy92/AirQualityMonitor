#pragma once

#include <stddef.h>
#include <stdint.h>

#include "provisioning/Credentials.h"

namespace airmonitor {
class LoggingService;
}

namespace airmonitor::provisioning {

// CredentialStore: keeps the Credentials as JSON in the ESP8266 EEPROM
// sector, a flash sector separate from LittleFS. So the credentials survive
// both a firmware upload and "Upload Filesystem Image" (uploadfs), and the
// web server cannot reach them. They are removed only by clear() (the reset
// button) or by a full flash erase.
//
// Its region of the sector is in platform/EepromLayout.h (shared with the
// promoted remote sensors, which a clear() leaves untouched).
// Layout of the region:  magic (4) | JSON length (2) | reserved (2) | CRC32 (4) | JSON
// A missing magic, a wrong length or CRC, or invalid content reads as
// "no credentials" (the device then starts the setup page).
class CredentialStore {
  public:
    static constexpr size_t kSize = 1024; // bytes of the region (= eeprom::kCredentialsSize)

    explicit CredentialStore(LoggingService& log) : mLog(log) {}

    bool load(Credentials& out);
    bool save(const Credentials& in);

    // Wipes the whole credentials region (the password is not left in flash).
    bool clear();

  private:
    LoggingService& mLog;
};

} // namespace airmonitor::provisioning
