#pragma once

#include <stdint.h>

namespace airmonitor::provisioning {

// LongPressDetector: debounced button state machine that reports a long
// press once, while the button is still held.
//
// Plain C++ (feed it the raw pin state and millis()): unit tested on the host.
class LongPressDetector {
  public:
    enum class Event : uint8_t { None, Pressed, LongPress, Released };

    explicit LongPressDetector(uint32_t holdMs, uint32_t debounceMs = 50)
        : mHoldMs(holdMs), mDebounceMs(debounceMs) {}

    // Call often (every loop). `pressed` is the raw, undebounced state.
    Event update(bool pressed, uint32_t nowMs);

    bool isPressed() const { return mStable; }

  private:
    uint32_t mHoldMs;
    uint32_t mDebounceMs;
    bool mRaw = false;
    bool mStable = false;
    bool mFired = false;
    uint32_t mRawChangedMs = 0;
    uint32_t mPressedSinceMs = 0;
};

} // namespace airmonitor::provisioning
