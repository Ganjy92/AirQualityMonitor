#pragma once

#include <Wire.h>
#include <math.h>

#include "IEnvironmentSource.h"
#include "ISensor.h"

namespace airmonitor {

// ENS160 gas sensor (TVOC, eCO2), usually sold on a combo board with an
// AHT21 temperature/humidity sensor.
//
// Temperature/humidity compensation for the ENS160 comes from:
//   1. the external environment source (e.g. BME280), when set and fresh;
//   2. otherwise the on-board AHT21, if present.
//
// The temperature/humidity values published to the API come from the
// AHT21 only for the quantities the external source cannot measure
// (e.g. humidity when the source is a BMP280).
class Ens160 : public ISensor {
public:
    Ens160(
        uint8_t ens160Address = 0x52,
        uint8_t aht21Address  = 0x38);

    // Call before initialize()/registration. nullptr = AHT21 only.
    void setEnvironmentSource(const IEnvironmentSource* source) { _env = source; }

    const char* name() const override;
    bool initialize() override;
    bool readOnce() override;

    const char* metrics() const override;

    void contribute(
        domain::business::Measurements& out,
        domain::business::MetricStatus status) const override;

    domain::business::MetricStatus status() const override;
    const char* lastError() const override;

    uint32_t interval() const override;

    // Where the last compensation values came from ("BME280", "AHT21",
    // "none"), for logging/diagnostics.
    const char* compensationSource() const { return _compSource; }

    // I2C address the ENS160 was found at (0x52 or 0x53).
    uint8_t address() const { return _ens160; }

private:
    bool probeEns160(uint8_t address);
    bool readAht21();
    bool readEns160();
    bool updateCompensation(float temperature, float humidity);

    // Which metrics the AHT21 publishes (those the source lacks).
    bool publishesTemperature() const { return !_env || !_env->hasTemperature(); }
    bool publishesHumidity() const { return !_env || !_env->hasHumidity(); }

private:
    uint8_t _ens160;
    uint8_t _aht21;

    const IEnvironmentSource* _env = nullptr;
    bool _ahtPresent = false;

    float _temperature = NAN;
    float _humidity = NAN;

    uint16_t _tvoc = 0;
    uint16_t _eco2 = 0;

    const char* _compSource = "none";

    domain::business::MetricStatus _status = domain::business::MetricStatus::Invalid;
    const char* _error = "";
};

}
