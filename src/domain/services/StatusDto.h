#pragma once

#include <stdint.h>

namespace airmonitor::domain::services {

// GET /api/v1/status: device diagnostics.
struct StatusDto {
    uint32_t timestamp = 0;
    const char* hostname = "";
    char ip[16] = {0};
    bool wifiConnected = false;
    bool apMode = false;
    bool standalone = false; // standalone mode: the device's own network, no Internet
    bool mdns = false;
    int32_t signalStrengthDbm = 0;
    uint32_t uptimeSeconds = 0;
    uint32_t freeHeap = 0;
    uint8_t heapFragmentation = 0;
    char resetReason[48] = {0};
    uint32_t freeStorage = 0;
    bool ntpSynced = false;
    const char* firmwareVersion = "";
    uint8_t sensorCount = 0;
    uint8_t remoteDeviceCount = 0;
    uint16_t historySamples = 0;
    bool simulated = false;
};

} // namespace airmonitor::domain::services
