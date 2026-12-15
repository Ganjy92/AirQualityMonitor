#pragma once

#include <stdint.h>

namespace airmonitor::domain::services {

// A generic remote value: name, value, unit.
struct RemoteReadingDto {
    const char* name = nullptr;
    const char* unit = nullptr;
    bool hasValue = false; // false when "value" is missing or not a number
    float value = 0.0f;
};

// POST /api/v1/remote: request body.
//
// Filled by the server from the JSON payload; the business layer validates
// the content (lengths, ranges, limits).
struct RemotePostRequestDto {
    static constexpr uint8_t kMaxSensors = 8;

    const char* device = nullptr;
    bool hasInterval = false;
    bool intervalIsNumber = false;
    float intervalSeconds = 0.0f;

    bool sensorsIsArray = false;
    uint16_t sensorsInPayload = 0;          // items in the payload (may exceed kMaxSensors)
    RemoteReadingDto sensors[kMaxSensors];  // the first kMaxSensors items
    uint8_t count = 0;
};

enum class RemotePostStatus : uint8_t {
    Ok,      // 200
    Invalid, // 400: the payload breaks the rules (see error)
    Full,    // 507: no free slot for a new device
};

// POST /api/v1/remote: outcome.
struct RemotePostResultDto {
    RemotePostStatus status = RemotePostStatus::Invalid;
    const char* error = "";  // human readable reason when status != Ok
    const char* device = ""; // echo of the device id when Ok
    uint8_t accepted = 0;    // values stored when Ok
};

// GET /api/v1/remote: one remote device and its latest values.
//
// Pushed item by item (see IBusiness::getRemote).
struct RemoteDeviceDto {
    static constexpr uint8_t kMaxSensors = RemotePostRequestDto::kMaxSensors;

    const char* device = "";
    const char* status = "invalid";
    uint32_t ageSeconds = 0;
    uint32_t intervalSeconds = 0;
    uint32_t updates = 0;
    RemoteReadingDto sensors[kMaxSensors];
    uint8_t count = 0;
};

} // namespace airmonitor::domain::services
