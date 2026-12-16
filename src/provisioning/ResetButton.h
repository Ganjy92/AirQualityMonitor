#pragma once

#include <stdint.h>

#include "provisioning/LongPressDetector.h"

namespace airmonitor {
class LoggingService;
}

namespace airmonitor::provisioning {

// ResetButton: a push button between `pin` and GND (INPUT_PULLUP, pressed =
// LOW). Held for `holdMs` while the device runs, update() returns true once.
//
// Default: the FLASH button of NodeMCU / Wemos boards (GPIO0 = D3). Do not
// hold it while powering on or resetting: GPIO0 low at boot starts the
// flash bootloader instead of the firmware.
class ResetButton {
  public:
    ResetButton(uint8_t pin, uint32_t holdMs, LoggingService& log)
        : mPin(pin), mHoldMs(holdMs), mDetector(holdMs), mLog(log) {}

    void begin();

    // Call every loop. True when the long press is reached.
    bool update(uint32_t nowMs);

  private:
    uint8_t mPin;
    uint32_t mHoldMs;
    LongPressDetector mDetector;
    LoggingService& mLog;
};

} // namespace airmonitor::provisioning
