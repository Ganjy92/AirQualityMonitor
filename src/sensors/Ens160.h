#pragma once

#include <Wire.h>
#include <math.h>
#include "ISensor.h"

namespace airmonitor {

class Ens160 : public ISensor {
public:
    Ens160(
        uint8_t ens160Address = 0x52,
        uint8_t aht21Address  = 0x38);

    const char* name() const override;
    bool initialize() override;
    bool readOnce() override;

    const char* metrics() const override;

    void contribute(
        Measurements& out,
        MetricStatus status) const override;

    MetricStatus status() const override;
    const char* lastError() const override;

    uint32_t interval() const override;

private:
    bool readAht21();
    bool readEns160();
    bool updateCompensation();

private:
    uint8_t _ens160;
    uint8_t _aht21;

    float _temperature = NAN;
    float _humidity = NAN;

    uint16_t _tvoc = 0;
    uint16_t _eco2 = 0;

    MetricStatus _status = MetricStatus::Invalid;
    const char* _error = "";
};

}