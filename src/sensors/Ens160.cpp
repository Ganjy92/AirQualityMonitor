#include "Ens160.h"

namespace airmonitor {

using namespace domain::business;

static constexpr uint8_t ENS160_PART_ID = 0x00; // reads 0x0160
static constexpr uint16_t ENS160_PART_ID_VALUE = 0x0160;

static constexpr uint8_t ENS160_OPMODE = 0x10;

static constexpr uint8_t ENS160_TEMP_IN = 0x13;
static constexpr uint8_t ENS160_RH_IN   = 0x15;

static constexpr uint8_t ENS160_DATA_TVOC = 0x22;
static constexpr uint8_t ENS160_DATA_ECO2 = 0x24;

Ens160::Ens160(
        uint8_t ens160Address,
        uint8_t aht21Address)
    : _ens160(ens160Address),
      _aht21(aht21Address) {
}

const char* Ens160::name() const {
    return _ahtPresent ? "ENS160+AHT21" : "ENS160";
}

const char* Ens160::metrics() const {
    if (publishesTemperature() && publishesHumidity()) {
        return "temperature,humidity,tvoc,eco2";
    }
    if (publishesHumidity()) {
        return "humidity,tvoc,eco2"; // e.g. BMP280: no humidity sensor
    }
    if (publishesTemperature()) {
        return "temperature,tvoc,eco2";
    }
    return "tvoc,eco2";
}

MetricStatus Ens160::status() const {
    return _status;
}

const char* Ens160::lastError() const {
    return _error;
}

uint32_t Ens160::interval() const {
    return 10000;
}

bool Ens160::initialize() {

    Wire.beginTransmission(_aht21);
    _ahtPresent = (Wire.endTransmission() == 0);

    // The AHT21 is mandatory only when it has to publish a metric.
    if (!_ahtPresent && (publishesTemperature() || publishesHumidity())) {
        _error = "AHT21 not found";
        return false;
    }

    // The ADDR pin selects 0x52 (low) or 0x53 (high): try the configured
    // address first, then the other one.
    const uint8_t preferred = _ens160;
    const uint8_t alternate = (preferred == 0x52) ? 0x53 : 0x52;

    if (!probeEns160(preferred) && !probeEns160(alternate)) {
        _ens160 = preferred;
        _error = "ENS160 not found (0x52/0x53)";
        return false;
    }

    Wire.beginTransmission(_ens160);
    Wire.write(ENS160_OPMODE);
    Wire.write(0x02);

    if (Wire.endTransmission() != 0) {
        _error = "ENS160 init failed";
        return false;
    }

    delay(100);

    _status = MetricStatus::Valid;
    _error = "";

    return true;
}

bool Ens160::readOnce() {

    // Compensation from the external source (NaN when missing or stale).
    const float envTemp = _env ? _env->compensationTemperature() : NAN;
    const float envHum  = _env ? _env->compensationHumidity() : NAN;

    // Read the AHT21 when it publishes a metric or must cover a gap.
    const bool needAht = _ahtPresent &&
        (publishesTemperature() || publishesHumidity() ||
         isnan(envTemp) || isnan(envHum));

    if (needAht && !readAht21()) {
        return false;
    }

    const float compTemp = !isnan(envTemp) ? envTemp : (needAht ? _temperature : NAN);
    const float compHum  = !isnan(envHum)  ? envHum  : (needAht ? _humidity : NAN);

    if (!isnan(compTemp) && !isnan(compHum)) {
        if (!updateCompensation(compTemp, compHum)) {
            return false;
        }
        if (!isnan(envTemp) && !isnan(envHum)) {
            _compSource = "BME280";
        } else if (isnan(envTemp) && isnan(envHum)) {
            _compSource = "AHT21";
        } else {
            _compSource = "BMP280+AHT21";
        }
        delay(50);
    } else {
        // No valid data: the ENS160 keeps its last (or default) compensation.
        _compSource = "none";
    }

    if (!readEns160()) {
        return false;
    }

    _status = MetricStatus::Valid;
    _error = "";

    return true;
}

bool Ens160::probeEns160(uint8_t address) {

    Wire.beginTransmission(address);
    Wire.write(ENS160_PART_ID);

    if (Wire.endTransmission(false) != 0) {
        return false;
    }

    if (Wire.requestFrom((int)address, 2) != 2) {
        return false;
    }

    const uint8_t lo = Wire.read();
    const uint8_t hi = Wire.read();

    if ((uint16_t)((hi << 8) | lo) != ENS160_PART_ID_VALUE) {
        return false;
    }

    _ens160 = address;
    return true;
}

bool Ens160::readAht21() {

    Wire.beginTransmission(_aht21);

    Wire.write(0xAC);
    Wire.write(0x33);
    Wire.write(0x00);

    if (Wire.endTransmission() != 0) {
        _error = "AHT21 trigger";
        return false;
    }

    delay(80);

    if (Wire.requestFrom((int)_aht21, 6) != 6) {
        _error = "AHT21 read";
        return false;
    }

    uint8_t data[6];

    for (int i = 0; i < 6; ++i) {
        data[i] = Wire.read();
    }

    uint32_t rawHum =
        ((uint32_t)data[1] << 12) |
        ((uint32_t)data[2] << 4)  |
        (data[3] >> 4);

    uint32_t rawTemp =
        ((uint32_t)(data[3] & 0x0F) << 16) |
        ((uint32_t)data[4] << 8) |
        data[5];

    _humidity =
        ((float)rawHum * 100.0f) /
        1048576.0f;

    _temperature =
        ((float)rawTemp * 200.0f) /
        1048576.0f - 50.0f;

    return true;
}

bool Ens160::updateCompensation(float temperature, float humidity) {

    // ENS160 format: Kelvin * 64 and %RH * 512 (unsigned 16 bit).
    uint16_t tempReg =
        (uint16_t)((temperature + 273.15f) * 64.0f);

    uint16_t rhReg =
        (uint16_t)(humidity * 512.0f);

    Wire.beginTransmission(_ens160);

    Wire.write(ENS160_TEMP_IN);
    Wire.write(tempReg & 0xFF);
    Wire.write((tempReg >> 8) & 0xFF);

    if (Wire.endTransmission() != 0) {
        _error = "ENS160 temp compensation";
        return false;
    }

    Wire.beginTransmission(_ens160);

    Wire.write(ENS160_RH_IN);
    Wire.write(rhReg & 0xFF);
    Wire.write((rhReg >> 8) & 0xFF);

    if (Wire.endTransmission() != 0) {
        _error = "ENS160 humidity compensation";
        return false;
    }

    return true;
}

bool Ens160::readEns160() {

    Wire.beginTransmission(_ens160);
    Wire.write(ENS160_DATA_TVOC);

    if (Wire.endTransmission(false) != 0) {
        _error = "ENS160 register";
        return false;
    }

    if (Wire.requestFrom((int)_ens160, 4) != 4) {
        _error = "ENS160 read";
        return false;
    }

    uint8_t tvocL = Wire.read();
    uint8_t tvocH = Wire.read();

    uint8_t eco2L = Wire.read();
    uint8_t eco2H = Wire.read();

    _tvoc =
        ((uint16_t)tvocH << 8) |
        tvocL;

    _eco2 =
        ((uint16_t)eco2H << 8) |
        eco2L;

    return true;
}

void Ens160::contribute(
    Measurements& out,
    MetricStatus status) const {

    if (publishesTemperature()) {
        out[kTemperature].value  = _temperature;
        out[kTemperature].status = status;
    }

    if (publishesHumidity()) {
        out[kHumidity].value  = _humidity;
        out[kHumidity].status = status;
    }

    out[kTvoc].value  = (float)_tvoc;
    out[kTvoc].status = status;

    out[kEco2].value  = (float)_eco2;
    out[kEco2].status = status;
}


}
