#pragma once

#include <stdint.h>

namespace airmonitor::provisioning {

// StatusLed: the on-board LED, used for short confirmations (e.g. 5 blinks
// when the credentials are erased). On ESP-12 / ESP-WROOM-02 boards it is
// on GPIO2 and lights up when the pin is LOW.
class StatusLed {
  public:
    StatusLed(uint8_t pin, bool activeLow) : mPin(pin), mActiveLow(activeLow) {}

    // Blocking (a second or two at most): `times` flashes, LED left off.
    void blink(uint8_t times, uint16_t onMs = 150, uint16_t offMs = 150);

  private:
    void set(bool on);

    uint8_t mPin;
    bool mActiveLow;
};

} // namespace airmonitor::provisioning
