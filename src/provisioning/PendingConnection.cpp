#include "PendingConnection.h"

namespace airmonitor::provisioning {

void PendingConnection::start(uint32_t nowMs) {
    mStartMs = nowMs;
    mActive = true;
    mLastProblem = Link::Connecting;
    mReason = "";
}

PendingConnection::Result PendingConnection::update(Link link, uint32_t nowMs) {
    if (!mActive) return Result::Wait;

    if (link == Link::Connected) {
        mActive = false;
        return Result::Confirmed;
    }
    if (link == Link::WrongPassword) {
        mActive = false;
        mReason = "password errata";
        return Result::Failed;
    }
    // While retrying the state goes back to "connecting": remember the
    // last real problem for the message.
    if (link != Link::Connecting) mLastProblem = link;

    if ((uint32_t)(nowMs - mStartMs) < mTimeoutMs) return Result::Wait;

    mActive = false;
    switch (mLastProblem) {
        case Link::NoNetwork: mReason = "rete non trovata: controlla il nome e che sia a 2,4 GHz"; break;
        case Link::Refused: mReason = "connessione rifiutata: controlla la password"; break;
        default: mReason = "nessuna risposta dalla rete"; break;
    }
    return Result::Failed;
}

} // namespace airmonitor::provisioning
