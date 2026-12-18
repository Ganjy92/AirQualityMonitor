#pragma once

#include <stddef.h>
#include <stdint.h>

namespace airmonitor::domain::business {

// IPlatform: what the business layer needs from the hardware/OS (clock,
// memory, network state).
//
// Implemented by platform/EspPlatform on the device and by a fake in the
// host unit tests, so the business layer has no Arduino dependency.
class IPlatform {
  public:
    struct NetworkInfo {
        bool connected = false;
        bool apMode = false;
        bool standalone = false; // own network only (standalone mode), no router
        bool mdns = false;
        int32_t rssi = 0;
        char ip[16] = {0};
    };

    virtual ~IPlatform() = default;

    virtual uint32_t nowMs() const = 0;          // millis()
    virtual uint32_t unixTime() const = 0;       // time(nullptr)
    virtual bool timeSynced() const = 0;         // NTP synced
    virtual uint32_t uptimeSeconds() const = 0;  // rollover-safe uptime

    virtual uint32_t freeHeap() const = 0;
    virtual uint8_t heapFragmentation() const = 0;
    virtual void resetReason(char* buf, size_t size) const = 0;
    virtual uint32_t freeStorage() const = 0;    // free filesystem bytes

    virtual NetworkInfo network() const = 0;
};

} // namespace airmonitor::domain::business
