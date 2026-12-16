#include "CredentialStore.h"

#include <EEPROM.h>
#include <string.h>

#include "platform/EepromLayout.h"
#include "platform/LoggingService.h"
#include "provisioning/CredentialsJson.h"

namespace airmonitor::provisioning {

namespace {

constexpr uint32_t kMagic = 0x31434D41; // "AMC1" little-endian
constexpr size_t kHeaderSize = 12;
constexpr size_t kMaxJson = CredentialStore::kSize - kHeaderSize;
static_assert(CredentialStore::kSize == platform::eeprom::kCredentialsSize, "see EepromLayout.h");

// Start of the credentials region in the EEPROM copy in RAM. begin() always
// takes the total size, so a commit() keeps the other regions.
uint8_t* region() {
    EEPROM.begin(platform::eeprom::kTotalSize);
    return EEPROM.getDataPtr() + platform::eeprom::kCredentialsOffset;
}

uint32_t crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

} // namespace

bool CredentialStore::load(Credentials& out) {
    const uint8_t* data = region();

    uint32_t magic = 0;
    uint16_t len = 0;
    uint32_t crc = 0;
    memcpy(&magic, data, 4);
    memcpy(&len, data + 4, 2);
    memcpy(&crc, data + 8, 4);

    bool ok = false;
    if (magic != kMagic) {
        mLog.info("Credenziali: nessuna configurazione salvata");
    } else if (len == 0 || len > kMaxJson || crc32(data + kHeaderSize, len) != crc) {
        mLog.error("Credenziali: dati salvati corrotti, configurazione da rifare");
    } else {
        Credentials c;
        const char* field = "";
        const char* error = "";
        if (json::read((const char*)data + kHeaderSize, len, c, error) && validate(c, field, error)) {
            out = c;
            ok = true;
        } else {
            mLog.error("Credenziali: contenuto non valido (%s), configurazione da rifare", error);
        }
    }
    EEPROM.end(); // frees the RAM copy of the sector
    return ok;
}

bool CredentialStore::save(const Credentials& in) {
    char jsonBuf[kMaxJson];
    const size_t len = json::write(in, jsonBuf, sizeof(jsonBuf));
    if (len == 0) {
        mLog.error("Credenziali: troppo grandi per essere salvate");
        return false;
    }

    uint8_t* data = region();
    memset(data, 0, kSize);
    const uint16_t len16 = (uint16_t)len;
    const uint32_t crc = crc32((const uint8_t*)jsonBuf, len);
    memcpy(data, &kMagic, 4);
    memcpy(data + 4, &len16, 2);
    memcpy(data + 8, &crc, 4);
    memcpy(data + kHeaderSize, jsonBuf, len);
    const bool ok = EEPROM.commit();
    EEPROM.end();
    memset(jsonBuf, 0, sizeof(jsonBuf));

    if (ok) {
        mLog.info("Credenziali salvate");
    } else {
        mLog.error("Credenziali: scrittura in flash fallita");
    }
    return ok;
}

bool CredentialStore::clear() {
    memset(region(), 0, kSize);
    const bool ok = EEPROM.commit();
    EEPROM.end();
    if (ok) {
        mLog.warn("Credenziali cancellate");
    } else {
        mLog.error("Credenziali: cancellazione fallita");
    }
    return ok;
}

} // namespace airmonitor::provisioning
