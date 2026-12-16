#include "EepromMetricSourceStore.h"

#include <EEPROM.h>
#include <string.h>

#include "platform/EepromLayout.h"
#include "platform/LoggingService.h"
#include "platform/MetricSourcesJson.h"

namespace airmonitor::platform {

using domain::business::RemoteMetricSources;

namespace {

constexpr uint32_t kMagic = 0x31534D41; // "AMS1" little-endian
constexpr size_t kHeaderSize = 12;      // magic (4) | length (2) | reserved (2) | CRC32 (4)
constexpr size_t kMaxJson = eeprom::kMetricSourcesSize - kHeaderSize;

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

bool EepromMetricSourceStore::load(RemoteMetricSources& out) {
    EEPROM.begin(eeprom::kTotalSize);
    const uint8_t* data = EEPROM.getConstDataPtr() + eeprom::kMetricSourcesOffset;

    uint32_t magic = 0;
    uint16_t len = 0;
    uint32_t crc = 0;
    memcpy(&magic, data, 4);
    memcpy(&len, data + 4, 2);
    memcpy(&crc, data + 8, 4);

    bool ok = false;
    if (magic != kMagic) {
        // Never saved: no promotion.
    } else if (len == 0 || len > kMaxJson || crc32(data + kHeaderSize, len) != crc) {
        mLog.error("Promozioni sensori remoti: dati corrotti, ignorati");
    } else if (!sourcesjson::read((const char*)data + kHeaderSize, len, out)) {
        mLog.error("Promozioni sensori remoti: contenuto non valido, ignorato");
    } else {
        ok = true;
    }
    EEPROM.end();
    return ok;
}

bool EepromMetricSourceStore::save(const RemoteMetricSources& sources) {
    char jsonBuf[kMaxJson];
    const size_t len = sourcesjson::write(sources, jsonBuf, sizeof(jsonBuf));
    if (len == 0) {
        mLog.error("Promozioni sensori remoti: troppo grandi per essere salvate");
        return false;
    }

    EEPROM.begin(eeprom::kTotalSize);
    uint8_t* data = EEPROM.getDataPtr() + eeprom::kMetricSourcesOffset;
    memset(data, 0, eeprom::kMetricSourcesSize);
    const uint16_t len16 = (uint16_t)len;
    const uint32_t crc = crc32((const uint8_t*)jsonBuf, len);
    memcpy(data, &kMagic, 4);
    memcpy(data + 4, &len16, 2);
    memcpy(data + 8, &crc, 4);
    memcpy(data + kHeaderSize, jsonBuf, len);
    const bool ok = EEPROM.commit();
    EEPROM.end();

    if (ok) {
        mLog.info("Promozioni sensori remoti salvate");
    } else {
        mLog.error("Promozioni sensori remoti: scrittura in flash fallita");
    }
    return ok;
}

} // namespace airmonitor::platform
