#pragma once

#include <stdint.h>
#include <time.h>

namespace airmonitor {

// TimeService: monotonic uptime immune to the millis() rollover (~49.7 days).
//
// update() must be called regularly (every loop) with the current millis():
// it accumulates the elapsed time in 64 bits using unsigned subtraction, which
// stays correct across the 32-bit wraparound.
//
// Pure logic, no Arduino dependency: unit tested on the host.
class TimeService {
  public:
    explicit TimeService(uint32_t startMs = 0) : mLastMs(startMs), mElapsedMs(0) {}

    // Feed the current millis() value.
    void update(uint32_t nowMs) {
        mElapsedMs += (uint32_t)(nowMs - mLastMs);
        mLastMs = nowMs;
    }

    // Compatibility alias used by the tests.
    void setNow(uint32_t nowMs) { update(nowMs); }

    uint64_t uptimeMs() const { return mElapsedMs; }
    uint32_t uptimeSeconds() const { return (uint32_t)(mElapsedMs / 1000u); }

    // True when `epoch` looks like a real wall clock time (i.e. NTP synced).
    static bool isEpochValid(time_t epoch) { return epoch > (time_t)1700000000; }

  private:
    uint32_t mLastMs;
    uint64_t mElapsedMs;
};

} // namespace airmonitor
