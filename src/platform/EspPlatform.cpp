#include "EspPlatform.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <string.h>
#include <time.h>

#include "network/WifiManager.h"
#include "platform/TimeService.h"

namespace airmonitor {

uint32_t EspPlatform::nowMs() const { return millis(); }

uint32_t EspPlatform::unixTime() const { return (uint32_t)time(nullptr); }

bool EspPlatform::timeSynced() const { return TimeService::isEpochValid(time(nullptr)); }

uint32_t EspPlatform::uptimeSeconds() const { return mTime.uptimeSeconds(); }

uint32_t EspPlatform::freeHeap() const { return ESP.getFreeHeap(); }

uint8_t EspPlatform::heapFragmentation() const { return ESP.getHeapFragmentation(); }

void EspPlatform::resetReason(char* buf, size_t size) const {
    if (size == 0) return;
    strncpy(buf, ESP.getResetReason().c_str(), size - 1);
    buf[size - 1] = '\0';
}

uint32_t EspPlatform::freeStorage() const {
    if (!mFsMounted) return 0;
    FSInfo info;
    return LittleFS.info(info) ? (uint32_t)(info.totalBytes - info.usedBytes) : 0;
}

domain::business::IPlatform::NetworkInfo EspPlatform::network() const {
    NetworkInfo n;
    n.connected = mWifi.isConnected();
    n.apMode = mWifi.isApActive();
    n.standalone = mWifi.isStandalone();
    n.mdns = mWifi.mdnsActive();
    n.rssi = mWifi.rssi();
    strncpy(n.ip, mWifi.ipAddress().c_str(), sizeof(n.ip) - 1);
    return n;
}

} // namespace airmonitor
