#include "ResetButton.h"

#include <Arduino.h>

#include "platform/LoggingService.h"

namespace airmonitor::provisioning {

void ResetButton::begin() { pinMode(mPin, INPUT_PULLUP); }

bool ResetButton::update(uint32_t nowMs) {
    switch (mDetector.update(digitalRead(mPin) == LOW, nowMs)) {
        case LongPressDetector::Event::Pressed:
            mLog.info("Tasto reset premuto: tienilo premuto %lu s per cancellare le credenziali",
                      (unsigned long)(mHoldMs / 1000u));
            return false;
        case LongPressDetector::Event::Released:
            mLog.info("Tasto reset rilasciato: credenziali invariate");
            return false;
        case LongPressDetector::Event::LongPress:
            return true;
        default:
            return false;
    }
}

} // namespace airmonitor::provisioning
