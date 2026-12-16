#include "LongPressDetector.h"

namespace airmonitor::provisioning {

LongPressDetector::Event LongPressDetector::update(bool pressed, uint32_t nowMs) {
    if (pressed != mRaw) {
        mRaw = pressed;
        mRawChangedMs = nowMs;
    }

    // A new stable state after `debounceMs` without changes.
    if (mRaw != mStable && (uint32_t)(nowMs - mRawChangedMs) >= mDebounceMs) {
        mStable = mRaw;
        if (mStable) {
            mPressedSinceMs = mRawChangedMs;
            mFired = false;
            return Event::Pressed;
        }
        return Event::Released;
    }

    if (mStable && !mFired && (uint32_t)(nowMs - mPressedSinceMs) >= mHoldMs) {
        mFired = true;
        return Event::LongPress;
    }
    return Event::None;
}

} // namespace airmonitor::provisioning
