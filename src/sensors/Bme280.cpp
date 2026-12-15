#include "Bme280.h"

#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace airmonitor {

using namespace domain::business;

namespace {

constexpr uint8_t kAddresses[] = {0x76, 0x77};

constexpr uint8_t kChipIdBmp280 = 0x58;
constexpr uint8_t kChipIdBme280 = 0x60;

constexpr uint8_t REG_CALIB_TP = 0x88; // 0x88..0x9F temperature/pressure, 0xA1 H1
constexpr uint8_t REG_CALIB_H1 = 0xA1;
constexpr uint8_t REG_CALIB_H2 = 0xE1; // 0xE1..0xE7
constexpr uint8_t REG_CHIP_ID = 0xD0;
constexpr uint8_t REG_RESET = 0xE0;
constexpr uint8_t REG_CTRL_HUM = 0xF2;
constexpr uint8_t REG_STATUS = 0xF3;
constexpr uint8_t REG_CTRL_MEAS = 0xF4;
constexpr uint8_t REG_CONFIG = 0xF5;
constexpr uint8_t REG_DATA = 0xF7; // press(3) temp(3) hum(2)

constexpr uint8_t kSoftReset = 0xB6;
constexpr uint8_t kCtrlHumX1 = 0x01;     // humidity oversampling x1
constexpr uint8_t kConfig = 0xA8;        // standby 1000 ms, IIR filter x4
constexpr uint8_t kCtrlMeasNormal = 0x27; // temp x1, press x1, normal mode

constexpr int32_t kAdcSkipped20 = 0x80000; // 20-bit value of a skipped measurement

inline uint16_t u16le(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline int16_t s16le(const uint8_t* p) { return (int16_t)u16le(p); }

} // namespace

const char* Bme280::name() const {
    switch (mDetected) {
        case Chip::Bme280: return "BME280";
        case Chip::Bmp280: return "BMP280";
        default: return "BME280/BMP280";
    }
}

const char* Bme280::metrics() const {
    switch (mDetected) {
        case Chip::Bme280: return "temperature,humidity,pressure";
        case Chip::Bmp280: return "temperature,pressure";
        default: return "";
    }
}

bool Bme280::readRegistersOnce(uint8_t reg, uint8_t* buf, uint8_t len, bool repeatedStart) {
    mRxWanted = len;
    mRxCount = 0;
    Wire.beginTransmission(mAddress);
    Wire.write(reg);
    mTxError = Wire.endTransmission(!repeatedStart);
    if (mTxError != 0) {
        return false;
    }
    mRxCount = (uint8_t)Wire.requestFrom((int)mAddress, (int)len);
    if (mRxCount != len) {
        while (Wire.available()) {
            Wire.read(); // drop a partial answer
        }
        return false;
    }
    for (uint8_t i = 0; i < len; ++i) {
        buf[i] = (uint8_t)Wire.read();
    }
    return true;
}

bool Bme280::readRegisters(uint8_t reg, uint8_t* buf, uint8_t len) {
    // Repeated start first (datasheet), then a plain STOP + read, which some
    // modules/buses handle better.
    for (uint8_t attempt = 0; attempt < kReadAttempts; ++attempt) {
        if (readRegistersOnce(reg, buf, len, attempt == 0)) {
            return true;
        }
        delay(2);
    }
    return false;
}

// Wire.endTransmission() codes: 1 data too long, 2 NACK on address,
// 3 NACK on data, 4 other error (e.g. SDA held low / bus busy).
void Bme280::setBusError(const char* what) {
    snprintf(mErrorBuf, sizeof(mErrorBuf), "%s (addr 0x%02X, tx=%u, rx=%u/%u)", what, mAddress,
             (unsigned)mTxError, (unsigned)mRxCount, (unsigned)mRxWanted);
    mError = mErrorBuf;
}

bool Bme280::fail(const char* what) {
    setBusError(what);
    mStatus = MetricStatus::Invalid;
    if (++mConsecutiveFailures >= kReinitAfterFailures) {
        mConsecutiveFailures = 0;
        // The chip may have been reset (brownout) or the bus disturbed:
        // re-detect and reconfigure it, keeping the diagnostic message.
        char saved[sizeof(mErrorBuf)];
        strncpy(saved, mErrorBuf, sizeof(saved));
        const bool ok = initialize();
        snprintf(mErrorBuf, sizeof(mErrorBuf), "%.56s; reinit %s", saved, ok ? "ok" : "failed");
        mError = mErrorBuf;
        mStatus = MetricStatus::Invalid;
    }
    return false;
}

bool Bme280::writeRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(mAddress);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool Bme280::probe(uint8_t address) {
    mAddress = address;
    uint8_t id = 0;
    if (!readRegisters(REG_CHIP_ID, &id, 1)) {
        return false;
    }
    if (id == kChipIdBme280) {
        mChip = Chip::Bme280;
        return true;
    }
    if (id == kChipIdBmp280) {
        mChip = Chip::Bmp280;
        return true;
    }
    return false;
}

bool Bme280::readCalibration() {
    uint8_t tp[24];
    if (!readRegisters(REG_CALIB_TP, tp, sizeof(tp))) {
        return false;
    }
    mT1 = u16le(&tp[0]);
    mT2 = s16le(&tp[2]);
    mT3 = s16le(&tp[4]);
    mP1 = u16le(&tp[6]);
    mP2 = s16le(&tp[8]);
    mP3 = s16le(&tp[10]);
    mP4 = s16le(&tp[12]);
    mP5 = s16le(&tp[14]);
    mP6 = s16le(&tp[16]);
    mP7 = s16le(&tp[18]);
    mP8 = s16le(&tp[20]);
    mP9 = s16le(&tp[22]);

    if (mChip != Chip::Bme280) {
        return true;
    }

    if (!readRegisters(REG_CALIB_H1, &mH1, 1)) {
        return false;
    }
    uint8_t h[7];
    if (!readRegisters(REG_CALIB_H2, h, sizeof(h))) {
        return false;
    }
    mH2 = s16le(&h[0]);
    mH3 = h[2];
    mH4 = (int16_t)(((int16_t)(int8_t)h[3] << 4) | (h[4] & 0x0F));
    mH5 = (int16_t)(((int16_t)(int8_t)h[5] << 4) | (h[4] >> 4));
    mH6 = (int8_t)h[6];
    return true;
}

bool Bme280::initialize() {
    mChip = Chip::None;
    for (uint8_t addr : kAddresses) {
        if (probe(addr)) {
            break;
        }
    }
    if (mChip == Chip::None) {
        mAddress = kAddresses[0];
        setBusError("BME280/BMP280 not found at 0x76/0x77, last try");
        return false;
    }

    if (!writeRegister(REG_RESET, kSoftReset)) {
        mError = "reset failed";
        return false;
    }
    delay(5);

    // Wait until the calibration data has been copied from NVM (bit 0).
    uint8_t st = 0x01;
    for (uint8_t i = 0; i < 20 && (st & 0x01); ++i) {
        delay(2);
        if (!readRegisters(REG_STATUS, &st, 1)) {
            st = 0x01;
        }
    }

    if (!readCalibration()) {
        setBusError("calibration read failed");
        return false;
    }

    // ctrl_hum takes effect only after a write to ctrl_meas.
    bool ok = true;
    if (mChip == Chip::Bme280) {
        ok = writeRegister(REG_CTRL_HUM, kCtrlHumX1);
    }
    ok = ok && writeRegister(REG_CONFIG, kConfig) && writeRegister(REG_CTRL_MEAS, kCtrlMeasNormal);
    if (!ok) {
        mError = "configuration failed";
        return false;
    }

    if (mDetected == Chip::None) {
        mDetected = mChip;
    }
    mStatus = MetricStatus::Valid;
    mError = "";
    return true;
}

bool Bme280::readOnce() {
    if (mChip == Chip::None) {
        return fail("not initialized");
    }

    uint8_t d[8];
    const uint8_t len = (mChip == Chip::Bme280) ? 8 : 6;
    if (!readRegisters(REG_DATA, d, len)) {
        return fail("data read failed");
    }

    const int32_t adcP = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
    const int32_t adcT = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
    if (adcT == kAdcSkipped20) {
        // First conversion not finished yet (right after power-up).
        mError = "no data yet";
        return false;
    }

    // --- Temperature (Bosch reference integer formula, 0.01 °C) ---
    int32_t var1 = ((((adcT >> 3) - ((int32_t)mT1 << 1))) * (int32_t)mT2) >> 11;
    int32_t var2 = (((((adcT >> 4) - (int32_t)mT1) * ((adcT >> 4) - (int32_t)mT1)) >> 12) *
                    (int32_t)mT3) >> 14;
    const int32_t tFine = var1 + var2;
    const float temperature = (float)((tFine * 5 + 128) >> 8) / 100.0f;

    // --- Pressure (64-bit formula, Pa in Q24.8) ---
    float pressure = NAN;
    if (adcP != kAdcSkipped20) {
        int64_t p1 = (int64_t)tFine - 128000;
        int64_t p2 = p1 * p1 * (int64_t)mP6;
        p2 = p2 + ((p1 * (int64_t)mP5) << 17);
        p2 = p2 + (((int64_t)mP4) << 35);
        p1 = ((p1 * p1 * (int64_t)mP3) >> 8) + ((p1 * (int64_t)mP2) << 12);
        p1 = ((((int64_t)1) << 47) + p1) * ((int64_t)mP1) >> 33;
        if (p1 != 0) {
            int64_t p = 1048576 - adcP;
            p = (((p << 31) - p2) * 3125) / p1;
            p1 = (((int64_t)mP9) * (p >> 13) * (p >> 13)) >> 25;
            p2 = (((int64_t)mP8) * p) >> 19;
            p = ((p + p1 + p2) >> 8) + (((int64_t)mP7) << 4);
            pressure = (float)((uint32_t)p) / 256.0f / 100.0f; // hPa
        }
    }

    // --- Humidity (BME280 only, % RH in Q22.10) ---
    float humidity = NAN;
    if (mChip == Chip::Bme280) {
        const int32_t adcH = ((int32_t)d[6] << 8) | d[7];
        if (adcH != 0x8000) {
            int32_t v = tFine - (int32_t)76800;
            v = (((((adcH << 14) - (((int32_t)mH4) << 20) - (((int32_t)mH5) * v)) + (int32_t)16384) >> 15) *
                 (((((((v * (int32_t)mH6) >> 10) * (((v * (int32_t)mH3) >> 11) + (int32_t)32768)) >> 10) +
                    (int32_t)2097152) * (int32_t)mH2 + 8192) >> 14));
            v = v - (((((v >> 15) * (v >> 15)) >> 7) * (int32_t)mH1) >> 4);
            v = v < 0 ? 0 : v;
            v = v > 419430400 ? 419430400 : v;
            humidity = (float)((uint32_t)v >> 12) / 1024.0f;
        }
    }

    if (isnan(pressure) || (mChip == Chip::Bme280 && isnan(humidity))) {
        return fail("invalid measurement");
    }

    mTemperature = temperature;
    mPressure = pressure;
    mHumidity = humidity;
    mHasReading = true;
    mLastReadMs = millis();
    mConsecutiveFailures = 0;
    mStatus = MetricStatus::Valid;
    mError = "";
    return true;
}

void Bme280::contribute(Measurements& out, MetricStatus status) const {
    out[kTemperature].value = mTemperature;
    out[kTemperature].status = status;
    out[kPressure].value = mPressure;
    out[kPressure].status = status;
    if (mDetected == Chip::Bme280) {
        out[kHumidity].value = mHumidity;
        out[kHumidity].status = status;
    }
}

bool Bme280::isFresh() const {
    return mHasReading && (uint32_t)(millis() - mLastReadMs) <= kMaxCompensationAgeMs;
}

float Bme280::compensationTemperature() const { return isFresh() ? mTemperature : NAN; }

float Bme280::compensationHumidity() const {
    return (mChip == Chip::Bme280 && isFresh()) ? mHumidity : NAN;
}

} // namespace airmonitor
