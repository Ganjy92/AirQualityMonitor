#include "AirQualityService.h"

#include <math.h>

namespace airmonitor::domain::business {

AirQualityService::AirQualityService(const AppConfig::Thresholds& thresholds)
    : mTh(thresholds), mHumid(false), mHumidSinceMs(0), mHoursAbove(0.0f) {}

DerivedMetrics AirQualityService::compute(const Measurements& in, uint32_t nowMs) {
    DerivedMetrics out;
    out.dewPoint.unit = unit::Celsius();
    out.absoluteHumidity.unit = unit::Gpm3();

    const MetricValue& temp = in[kTemperature];
    const MetricValue& hum = in[kHumidity];

    // --- Temperature & humidity derived metrics ---
    if (temp.isValid() && hum.isValid()) {
        const float dp = metrics::dewPointC(temp.value, hum.value);
        const float ah = metrics::absoluteHumidityGpm3(temp.value, hum.value);
        if (!isnan(dp)) out.dewPoint.set(dp, MetricStatus::Valid);
        if (!isnan(ah)) out.absoluteHumidity.set(ah, MetricStatus::Valid);
    }
    if (temp.isValid()) {
        out.comfort.set((float)metrics::comfortIndicator(temp.value, mTh.comfortLow, mTh.comfortHigh),
                        MetricStatus::Valid);
    }

    // --- Ventilation (only if measured CO2 is available) ---
    if (in[kCo2].isValid()) {
        out.ventilation.set(
            (float)metrics::ventilationIndicator(in[kCo2].value, mTh.ventilationGood, mTh.ventilationPoor),
            MetricStatus::Valid);
    }

    // --- Humidity at the wall surface: calculated from the room air and the
    //     wall temperature, unless it is measured directly ---
    const MetricValue& surfaceTemperature = in[kSurfaceTemperature];
    const MetricValue& surfaceHumidity = in[kSurfaceHumidity];
    out.calculatedSurfaceHumidity.unit = unit::Percent();
    if (!surfaceHumidity.isValid() && surfaceTemperature.isValid() && temp.isValid() && hum.isValid()) {
        const float rh = metrics::surfaceRelativeHumidity(temp.value, hum.value, surfaceTemperature.value);
        if (!isnan(rh)) out.calculatedSurfaceHumidity.set(rh, MetricStatus::Valid);
    }

    // --- Mold risk: humidity above threshold, tracked over time. The best
    //     available humidity: at the wall (measured, then calculated) with
    //     the surface threshold, otherwise the room air with its threshold ---
    float moldRh = NAN;
    float moldThreshold = mTh.moldHumidity;
    MoldRiskBasis basis = MoldRiskBasis::Room;
    if (surfaceHumidity.isValid()) {
        moldRh = surfaceHumidity.value;
        moldThreshold = mTh.moldSurfaceHumidity;
        basis = MoldRiskBasis::SurfaceMeasured;
    } else if (out.calculatedSurfaceHumidity.isValid()) {
        moldRh = out.calculatedSurfaceHumidity.value;
        moldThreshold = mTh.moldSurfaceHumidity;
        basis = MoldRiskBasis::SurfaceCalculated;
    } else if (hum.isValid()) {
        moldRh = hum.value;
    }
    if (basis != mBasis) {
        // Another humidity (and threshold): restart the persistence timer.
        mBasis = basis;
        mHumid = false;
        mHoursAbove = 0.0f;
    }
    out.moldRiskBasis = basis;
    if (!isnan(moldRh)) {
        if (moldRh >= moldThreshold) {
            if (!mHumid) {
                mHumid = true;
                mHumidSinceMs = nowMs;
            }
            mHoursAbove = (float)(uint32_t)(nowMs - mHumidSinceMs) / 3600000.0f;
        } else {
            mHumid = false;
            mHoursAbove = 0.0f;
        }
        out.moldRisk.set(
            (float)metrics::moldRisk(moldRh, moldThreshold, mHoursAbove, mTh.moldPersistenceHours),
            MetricStatus::Valid);
        out.moldHumidity = moldRh;
        out.moldThreshold = moldThreshold;
        out.moldHoursAbove = mHoursAbove;
    }

    // --- Condensation risk (only if dew point AND surface temperature exist) ---
    if (out.dewPoint.isValid() && surfaceTemperature.isValid()) {
        out.condensationRisk.set(
            (float)metrics::condensationRisk(out.dewPoint.value, surfaceTemperature.value, mTh.condensationMargin),
            MetricStatus::Valid);
    }

    return out;
}

uint8_t AirQualityService::warnings(const Measurements& in, const DerivedMetrics& d, Warning* out,
                                    uint8_t maxCount) const {
    uint8_t n = 0;
    auto add = [&](const char* code, Severity sev, const char* msg) {
        if (n < maxCount) {
            out[n].code = code;
            out[n].severity = sev;
            out[n].message = msg;
            ++n;
        }
    };

    const MetricValue& hum = in[kHumidity];
    if (hum.isValid()) {
        if (hum.value >= mTh.veryHighHumidity) {
            add("HIGH_HUMIDITY", Severity::Error, "Umidità molto elevata: possibile condensa.");
        } else if (hum.value >= mTh.highHumidity) {
            add("HIGH_HUMIDITY", Severity::Warning, "Umidità elevata: si consiglia di arieggiare la stanza.");
        } else if (hum.value < mTh.lowHumidity) {
            add("LOW_HUMIDITY", Severity::Info, "Aria secca: umidità sotto il 30%.");
        }
    }

    if (d.comfort.isValid() && d.comfort.value >= 1.0f) {
        add("TEMPERATURE", d.comfort.value >= 2.0f ? Severity::Warning : Severity::Info,
            "Temperatura fuori dal range di comfort.");
    }

    if (d.moldRisk.isValid()) {
        const bool wall = d.moldRiskBasis != MoldRiskBasis::Room;
        if (d.moldRisk.value >= 2.0f) {
            add("MOLD_RISK", Severity::Error,
                wall ? "Umidità elevata sulla superficie del muro da molte ore: rischio muffa."
                     : "Umidità elevata da molte ore: rischio muffa.");
        } else if (d.moldRisk.value >= 1.0f) {
            add("MOLD_RISK", Severity::Info,
                wall ? "Umidità sulla superficie del muro sopra la soglia muffa: monitorare."
                     : "Umidità sopra la soglia muffa: monitorare.");
        }
    }

    if (d.ventilation.isValid()) {
        if (d.ventilation.value >= 2.0f) {
            add("VENTILATION", Severity::Warning, "Concentrazione di CO2 elevata: arieggiare la stanza.");
        } else if (d.ventilation.value >= 1.0f) {
            add("VENTILATION", Severity::Info, "CO2 in aumento: valutare un ricambio d'aria.");
        }
    }

    if (d.condensationRisk.isValid()) {
        if (d.condensationRisk.value >= 2.0f) {
            add("CONDENSATION", Severity::Error, "Condensa probabile sulle superfici fredde.");
        } else if (d.condensationRisk.value >= 1.0f) {
            add("CONDENSATION", Severity::Warning, "Attenzione: possibile condensa sulle superfici fredde.");
        }
    }

    if (in[kPm25].isValid() && in[kPm25].value > mTh.pm25High) {
        add("PM25", Severity::Warning, "Particolato PM2.5 elevato.");
    }

    return n;
}

} // namespace airmonitor::domain::business
