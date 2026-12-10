#include "Ens160.h"

namespace airmonitor {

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
    return "ENS160+AHT21";
}

const char* Ens160::metrics() const {
    return "temperature,humidity,tvoc,eco2";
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

    if (Wire.endTransmission() != 0) {
        _error = "AHT21 not found";
        return false;
    }

    Wire.beginTransmission(_ens160);

    if (Wire.endTransmission() != 0) {
        _error = "ENS160 not found";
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

    if (!readAht21()) {
        return false;
    }

    if (!updateCompensation()) {
        return false;
    }

    delay(50);

    if (!readEns160()) {
        return false;
    }

    _status = MetricStatus::Valid;
    _error = "";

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

bool Ens160::updateCompensation() {

    int16_t tempReg =
        (int16_t)((_temperature + 273.15f) * 64.0f);

    uint16_t rhReg =
        (uint16_t)(_humidity * 512.0f);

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

    out[kTemperature].value  = _temperature;
    out[kTemperature].status = status;

    out[kHumidity].value  = _humidity;
    out[kHumidity].status = status;

    out[kTvoc].value  = (float)_tvoc;
    out[kTvoc].status = status;

    out[kEco2].value  = (float)_eco2;
    out[kEco2].status = status;
}


}