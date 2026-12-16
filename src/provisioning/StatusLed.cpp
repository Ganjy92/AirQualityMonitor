#include "StatusLed.h"

#include <Arduino.h>

namespace airmonitor::provisioning {

void StatusLed::set(bool on) { digitalWrite(mPin, (on != mActiveLow) ? HIGH : LOW); }

void StatusLed::blink(uint8_t times, uint16_t onMs, uint16_t offMs) {
    set(false);
    pinMode(mPin, OUTPUT);
    for (uint8_t i = 0; i < times; ++i) {
        set(true);
        delay(onMs); // delay() lets the Wi-Fi stack run
        set(false);
        delay(offMs);
    }
}

} // namespace airmonitor::provisioning
