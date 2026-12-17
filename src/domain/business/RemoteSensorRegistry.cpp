#include "RemoteSensorRegistry.h"

#include <math.h>
#include <string.h>

namespace airmonitor::domain::business {

namespace {

bool noControlChars(const char* s) {
    for (const unsigned char* p = (const unsigned char*)s; *p; ++p) {
        if (*p < 0x20 || *p == 0x7F) {
            return false;
        }
    }
    return true;
}

void copyString(char* dst, const char* src, size_t size) {
    strncpy(dst, src, size - 1);
    dst[size - 1] = '\0';
}

} // namespace

RemoteSensorRegistry::RemoteSensorRegistry(uint8_t staleAfterIntervals)
    : mStaleAfterIntervals(staleAfterIntervals == 0 ? 1 : staleAfterIntervals) {}

bool RemoteSensorRegistry::isValidId(const char* id) {
    if (id == nullptr) return false;
    const size_t len = strlen(id);
    if (len == 0 || len >= kIdLen) return false;
    for (size_t i = 0; i < len; ++i) {
        const char c = id[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

bool RemoteSensorRegistry::isValidName(const char* name) {
    if (name == nullptr) return false;
    const size_t len = strlen(name);
    return len > 0 && len < kNameLen && noControlChars(name);
}

bool RemoteSensorRegistry::isValidUnit(const char* unit) {
    if (unit == nullptr) return false;
    return strlen(unit) < kUnitLen && noControlChars(unit);
}

const RemoteSensorRegistry::Device* RemoteSensorRegistry::findDevice(const char* id) const {
    if (id == nullptr) return nullptr;
    const int i = find(id);
    return i < 0 ? nullptr : &mDevices[i];
}

const RemoteSensorRegistry::Reading* RemoteSensorRegistry::taggedReading(const Device& d, uint8_t tag) {
    if (tag == kNoTag) return nullptr;
    for (uint8_t r = 0; r < d.count; ++r) {
        if (d.readings[r].tag == tag) return &d.readings[r];
    }
    return nullptr;
}

int RemoteSensorRegistry::find(const char* id) const {
    for (uint8_t i = 0; i < kMaxDevices; ++i) {
        if (mDevices[i].used && strcmp(mDevices[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

uint32_t RemoteSensorRegistry::expireMs(const Device& d) const {
    const uint32_t twice = staleWindowMs(d) * 2u;
    return twice > kMinExpireMs ? twice : kMinExpireMs;
}

RemoteSensorRegistry::UpdateResult RemoteSensorRegistry::update(const char* id, const Reading* readings,
                                                                uint8_t count, uint32_t intervalMs,
                                                                uint32_t nowMs) {
    if (!isValidId(id) || readings == nullptr || count == 0 || count > kMaxReadings) {
        return UpdateResult::Invalid;
    }
    for (uint8_t i = 0; i < count; ++i) {
        if (!isValidName(readings[i].name) || !isValidUnit(readings[i].unit) || !isfinite(readings[i].value) ||
            readings[i].tag > kNoTag) {
            return UpdateResult::Invalid;
        }
    }

    int slot = find(id);
    if (slot < 0) {
        purge(nowMs);
        for (uint8_t i = 0; i < kMaxDevices; ++i) {
            if (!mDevices[i].used) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            return UpdateResult::Full;
        }
        mDevices[slot] = Device();
        mDevices[slot].used = true;
        copyString(mDevices[slot].id, id, kIdLen);
    }

    Device& d = mDevices[slot];
    if (intervalMs == 0) intervalMs = kDefaultIntervalMs;
    if (intervalMs < kMinIntervalMs) intervalMs = kMinIntervalMs;
    if (intervalMs > kMaxIntervalMs) intervalMs = kMaxIntervalMs;
    d.intervalMs = intervalMs;

    d.count = count;
    for (uint8_t i = 0; i < count; ++i) {
        copyString(d.readings[i].name, readings[i].name, kNameLen);
        copyString(d.readings[i].unit, readings[i].unit, kUnitLen);
        d.readings[i].value = readings[i].value;
        d.readings[i].tag = readings[i].tag;
    }
    d.lastUpdateMs = nowMs;
    ++d.updates;
    return UpdateResult::Ok;
}

void RemoteSensorRegistry::purge(uint32_t nowMs) {
    for (uint8_t i = 0; i < kMaxDevices; ++i) {
        Device& d = mDevices[i];
        if (d.used && ageMs(d, nowMs) > expireMs(d)) {
            d = Device();
        }
    }
}

uint8_t RemoteSensorRegistry::deviceCount() const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < kMaxDevices; ++i) {
        if (mDevices[i].used) ++n;
    }
    return n;
}

const RemoteSensorRegistry::Device* RemoteSensorRegistry::deviceAt(uint8_t index) const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < kMaxDevices; ++i) {
        if (!mDevices[i].used) continue;
        if (n == index) return &mDevices[i];
        ++n;
    }
    return nullptr;
}

MetricStatus RemoteSensorRegistry::statusOf(const Device& d, uint32_t nowMs) const {
    return ageMs(d, nowMs) > staleWindowMs(d) ? MetricStatus::Stale : MetricStatus::Valid;
}

} // namespace airmonitor::domain::business
