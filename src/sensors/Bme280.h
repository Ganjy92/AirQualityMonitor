#pragma once

#include <stdint.h>

#include "ISensor.h"
#include "IEnvironmentSource.h"

namespace airmonitor {

// Bosch BME280 / BMP280 driver (I2C, no external library).
//
// The chip is auto-detected at 0x76 or 0x77 and identified by its chip ID:
//   BME280 (0x60) -> temperature, humidity, pressure
//   BMP280 (0x58) -> temperature, pressure (no humidity sensor)
//
// The sensor runs in normal mode (one conversion every second, IIR filter
// x4), so readOnce() only reads the latest result and never waits.
//
// It also acts as the compensation source for the ENS160 gas sensor.
class Bme280 : public ISensor, public IEnvironmentSource {
  public:
    Bme280() = default;

    // ISensor
    const char* name() const override;
    bool initialize() override;
    bool readOnce() override;
    const char* metrics() const override;
    void contribute(domain::business::Measurements& out, domain::business::MetricStatus status) const override;
    domain::business::MetricStatus status() const override { return mStatus; }
    const char* lastError() const override { return mError; }
    uint32_t interval() const override { return 5000; }

    // IEnvironmentSource
    // Based on the chip found at startup: stable even while re-initializing.
    bool hasTemperature() const override { return mDetected != Chip::None; }
    bool hasHumidity() const override { return mDetected == Chip::Bme280; }
    float compensationTemperature() const override;
    float compensationHumidity() const override;

    uint8_t address() const { return mAddress; }

  private:
    enum class Chip : uint8_t { None, Bmp280, Bme280 };

    // Compensation values older than this are not used (ms).
    static constexpr uint32_t kMaxCompensationAgeMs = 30000;
    // I2C attempts per register read, and consecutive failed readOnce()
    // calls after which the sensor is re-initialized.
    static constexpr uint8_t kReadAttempts = 3;
    static constexpr uint8_t kReinitAfterFailures = 3;

    bool probe(uint8_t address);
    bool readCalibration();
    bool readRegisters(uint8_t reg, uint8_t* buf, uint8_t len);
    bool readRegistersOnce(uint8_t reg, uint8_t* buf, uint8_t len, bool repeatedStart);
    void setBusError(const char* what);
    bool fail(const char* what);
    bool writeRegister(uint8_t reg, uint8_t value);
    bool isFresh() const;

    Chip mChip = Chip::None;     // chip currently configured
    Chip mDetected = Chip::None; // first chip ever detected
    uint8_t mAddress = 0;

    // Factory calibration (datasheet section 4.2.2).
    uint16_t mT1 = 0;
    int16_t mT2 = 0, mT3 = 0;
    uint16_t mP1 = 0;
    int16_t mP2 = 0, mP3 = 0, mP4 = 0, mP5 = 0, mP6 = 0, mP7 = 0, mP8 = 0, mP9 = 0;
    uint8_t mH1 = 0, mH3 = 0;
    int16_t mH2 = 0, mH4 = 0, mH5 = 0;
    int8_t mH6 = 0;

    float mTemperature = 0.0f; // °C
    float mHumidity = 0.0f;    // % RH
    float mPressure = 0.0f;    // hPa
    bool mHasReading = false;
    uint32_t mLastReadMs = 0;

    domain::business::MetricStatus mStatus = domain::business::MetricStatus::Invalid;
    const char* mError = "";

    // Diagnostics of the last I2C transaction.
    uint8_t mTxError = 0; // Wire.endTransmission() result (0 = ok)
    uint8_t mRxCount = 0; // bytes received
    uint8_t mRxWanted = 0;
    uint8_t mConsecutiveFailures = 0;
    char mErrorBuf[72] = {0};
};

} // namespace airmonitor
