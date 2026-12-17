#pragma once

#include <stdint.h>

namespace airmonitor::provisioning {

// PendingConnection: decides the fate of credentials just saved from the
// setup page, which have never connected yet.
//
//  - the station connects            -> Confirmed (credentials kept for good)
//  - wrong password                  -> Failed at once
//  - no connection within `timeoutMs` -> Failed, with the most likely reason
//
// Credentials that already worked once are not watched: a router that is
// off for a while must not send the device back to the setup page.
//
// Plain C++ (feed it the link state and millis()): unit tested on the host.
class PendingConnection {
  public:
    enum class Link : uint8_t { Connecting, Connected, WrongPassword, NoNetwork, Refused };
    enum class Result : uint8_t { Wait, Confirmed, Failed };

    explicit PendingConnection(uint32_t timeoutMs) : mTimeoutMs(timeoutMs) {}

    void start(uint32_t nowMs);

    // Returns Confirmed or Failed once, then Wait.
    Result update(Link link, uint32_t nowMs);

    // Why it failed (static Italian text for the setup page).
    const char* reason() const { return mReason; }

  private:
    uint32_t mTimeoutMs;
    uint32_t mStartMs = 0;
    bool mActive = false;
    Link mLastProblem = Link::Connecting;
    const char* mReason = "";
};

} // namespace airmonitor::provisioning
