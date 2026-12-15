#pragma once

#include "domain/business/IPlatform.h"

namespace airmonitor {

class TimeService;
class WifiManager;

// EspPlatform: IPlatform for the ESP8266 (millis, NTP time, heap, LittleFS,
// Wi-Fi state).
class EspPlatform : public domain::business::IPlatform {
  public:
    EspPlatform(const TimeService& time, const WifiManager& wifi) : mTime(time), mWifi(wifi) {}

    void setFsMounted(bool mounted) { mFsMounted = mounted; }

    uint32_t nowMs() const override;
    uint32_t unixTime() const override;
    bool timeSynced() const override;
    uint32_t uptimeSeconds() const override;
    uint32_t freeHeap() const override;
    uint8_t heapFragmentation() const override;
    void resetReason(char* buf, size_t size) const override;
    uint32_t freeStorage() const override;
    NetworkInfo network() const override;

  private:
    const TimeService& mTime;
    const WifiManager& mWifi;
    bool mFsMounted = false;
};

} // namespace airmonitor
