#pragma once

namespace airmonitor {

// IEnvironmentSource: a sensor that can feed ambient temperature and
// humidity to another sensor for compensation (e.g. BME280 -> ENS160).
class IEnvironmentSource {
  public:
    virtual ~IEnvironmentSource() = default;

    // Which quantities this source can measure at all.
    virtual bool hasTemperature() const = 0;
    virtual bool hasHumidity() const = 0;

    // Latest values, or NaN when not available or too old to be trusted.
    virtual float compensationTemperature() const = 0; // °C
    virtual float compensationHumidity() const = 0;    // % RH
};

} // namespace airmonitor
