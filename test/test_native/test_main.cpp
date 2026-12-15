// Host unit tests (pio test -e native). Pure logic only, no Arduino.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "AppConfig.h"
#include "DerivedMetrics.h"
#include "Measurements.h"
#include "MetricValue.h"
#include "sensors/MockSensor.h"
#include "sensors/SensorManager.h"
#include "services/AirQualityService.h"
#include "services/HistoryService.h"
#include "services/RemoteSensorRegistry.h"
#include "services/TimeService.h"

using namespace airmonitor;

void setUp() {}
void tearDown() {}

// ---------------------------------------------------------------- formulas

void test_dew_point() {
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 9.3f, metrics::dewPointC(20.0f, 50.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 30.0f, metrics::dewPointC(30.0f, 100.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 10.0f, metrics::dewPointC(10.0f, 100.0f));
    TEST_ASSERT_TRUE(isnan(metrics::dewPointC(200.0f, 50.0f)));
    TEST_ASSERT_TRUE(isnan(metrics::dewPointC(20.0f, 150.0f)));
    TEST_ASSERT_TRUE(isnan(metrics::dewPointC(20.0f, 0.0f)));
}

void test_absolute_humidity() {
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 8.6f, metrics::absoluteHumidityGpm3(20.0f, 50.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 30.4f, metrics::absoluteHumidityGpm3(30.0f, 100.0f));
    TEST_ASSERT_TRUE(isnan(metrics::absoluteHumidityGpm3(200.0f, 50.0f)));
    TEST_ASSERT_TRUE(isnan(metrics::absoluteHumidityGpm3(20.0f, -10.0f)));
}

void test_indicators() {
    TEST_ASSERT_EQUAL_INT(0, metrics::comfortIndicator(21.0f, 18.0f, 26.0f));
    TEST_ASSERT_EQUAL_INT(1, metrics::comfortIndicator(17.0f, 18.0f, 26.0f));
    TEST_ASSERT_EQUAL_INT(2, metrics::comfortIndicator(30.0f, 18.0f, 26.0f));

    TEST_ASSERT_EQUAL_INT(0, metrics::ventilationIndicator(600.0f, 800.0f, 1000.0f));
    TEST_ASSERT_EQUAL_INT(1, metrics::ventilationIndicator(900.0f, 800.0f, 1000.0f));
    TEST_ASSERT_EQUAL_INT(2, metrics::ventilationIndicator(1200.0f, 800.0f, 1000.0f));

    TEST_ASSERT_EQUAL_INT(0, metrics::moldRisk(60.0f, 70.0f, 0.0f, 6.0f));
    TEST_ASSERT_EQUAL_INT(1, metrics::moldRisk(75.0f, 70.0f, 1.0f, 6.0f));
    TEST_ASSERT_EQUAL_INT(2, metrics::moldRisk(75.0f, 70.0f, 7.0f, 6.0f));

    TEST_ASSERT_EQUAL_INT(2, metrics::condensationRisk(12.0f, 11.0f, 2.0f));
    TEST_ASSERT_EQUAL_INT(1, metrics::condensationRisk(12.0f, 13.0f, 2.0f));
    TEST_ASSERT_EQUAL_INT(0, metrics::condensationRisk(12.0f, 18.0f, 2.0f));
}

void test_thresholds_defaults() {
    AppConfig config;
    TEST_ASSERT_EQUAL_FLOAT(18.0f, config.thresholds.comfortLow);
    TEST_ASSERT_EQUAL_FLOAT(26.0f, config.thresholds.comfortHigh);
    TEST_ASSERT_EQUAL_FLOAT(70.0f, config.thresholds.highHumidity);
    TEST_ASSERT_EQUAL_FLOAT(80.0f, config.thresholds.veryHighHumidity);
    TEST_ASSERT_EQUAL_FLOAT(800.0f, config.thresholds.ventilationGood);
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, config.thresholds.ventilationPoor);
    TEST_ASSERT_EQUAL_UINT32(288u, config.historyCapacity());
}

// ---------------------------------------------------------------- values

void test_invalid_values() {
    MetricValue v;
    TEST_ASSERT_TRUE(v.isInvalid());
    TEST_ASSERT_FALSE(v.isValid());

    v.set(20.0f, MetricStatus::Valid);
    TEST_ASSERT_TRUE(v.isValid());
    TEST_ASSERT_FALSE(v.isInvalid());

    v.set(20.0f, MetricStatus::Stale);
    TEST_ASSERT_FALSE(v.isValid());
    TEST_ASSERT_FALSE(v.isInvalid());
}

void test_metric_mask_parsing() {
    const uint16_t mask = metricMaskFromList("temperature, humidity,co2,unknown");
    TEST_ASSERT_EQUAL_HEX16((1u << kTemperature) | (1u << kHumidity) | (1u << kCo2), mask);
    TEST_ASSERT_EQUAL_HEX16(0, metricMaskFromList(""));
    TEST_ASSERT_EQUAL_HEX16(0, metricMaskFromList(nullptr));
}

// ---------------------------------------------------------------- history

Sample makeSample(uint32_t ts, float v0) {
    Sample s;
    s.timestamp = ts;
    s.set(0, v0);
    return s;
}

void test_ring_buffer_overwrite() {
    HistoryService history(4);
    for (uint32_t i = 0; i < 4; ++i) {
        history.push(makeSample(1000 + i, (float)i));
    }
    TEST_ASSERT_EQUAL_UINT16(4, history.size());

    // A 5th sample overwrites the oldest one (timestamp 1000).
    history.push(makeSample(1004, 4.0f));
    TEST_ASSERT_EQUAL_UINT16(4, history.size());
    TEST_ASSERT_EQUAL_UINT32(1001u, history.at(0).timestamp); // oldest
    TEST_ASSERT_EQUAL_UINT32(1004u, history.at(3).timestamp); // newest
    TEST_ASSERT_EQUAL_UINT32(1004u, history.latest()->timestamp);
    for (uint16_t i = 0; i < 4; ++i) {
        TEST_ASSERT_TRUE(history.at(i).isValid(0));
        TEST_ASSERT_FALSE(history.at(i).isValid(1));
    }
}

void test_statistics() {
    HistoryService history(10);
    history.push(makeSample(1000, 10.0f));
    history.push(makeSample(1300, 20.0f));
    history.push(makeSample(1600, 30.0f));

    Statistics stats = history.computeStatistics();
    TEST_ASSERT_TRUE(stats.valid[0]);
    TEST_ASSERT_FALSE(stats.valid[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, stats.min[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, stats.max[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.0f, stats.mean[0]);
    TEST_ASSERT_EQUAL_UINT32(3u, stats.count[0]);

    // Window of 300 s from the newest sample: only 20 and 30.
    Statistics win = history.computeStatisticsForWindow(300);
    TEST_ASSERT_EQUAL_UINT32(2u, win.count[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 25.0f, win.mean[0]);

    HistoryService empty(10);
    Statistics emptyStats = empty.computeStatistics();
    TEST_ASSERT_FALSE(emptyStats.valid[0]);
    TEST_ASSERT_EQUAL_UINT16(0, empty.size());
    TEST_ASSERT_NULL(empty.latest());
}

void test_history_aggregation() {
    HistoryService history(10);
    Measurements m;
    m[kTemperature].set(20.0f, MetricStatus::Valid);
    m[kHumidity].set(50.0f, MetricStatus::Stale); // stale values are ignored
    history.accumulate(m);
    m[kTemperature].set(22.0f, MetricStatus::Valid);
    history.accumulate(m);

    TEST_ASSERT_TRUE(history.commit(1234));
    TEST_ASSERT_EQUAL_UINT16(1, history.size());
    const Sample& s = history.at(0);
    TEST_ASSERT_EQUAL_UINT32(1234u, s.timestamp);
    TEST_ASSERT_TRUE(s.isValid(kTemperature));
    TEST_ASSERT_FALSE(s.isValid(kHumidity));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 21.0f, s.values[kTemperature]);

    // Nothing accumulated -> nothing stored.
    TEST_ASSERT_FALSE(history.commit(2000));
    TEST_ASSERT_EQUAL_UINT16(1, history.size());
}

// ---------------------------------------------------------------- time

void test_millis_rollover() {
    TimeService t(0);
    t.update(0);
    TEST_ASSERT_EQUAL_UINT32(0u, (uint32_t)t.uptimeMs());

    t.update(1000);
    TEST_ASSERT_EQUAL_UINT32(1000u, (uint32_t)t.uptimeMs());
    TEST_ASSERT_EQUAL_UINT32(1u, t.uptimeSeconds());

    // Just before the wrap...
    t.update(0xFFFFFFFFu);
    TEST_ASSERT_TRUE(t.uptimeMs() == 0xFFFFFFFFull);

    // ...millis() wraps to a small value: uptime keeps growing.
    t.update(5000u);
    TEST_ASSERT_TRUE(t.uptimeMs() == 0xFFFFFFFFull + 5001ull);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)((0xFFFFFFFFull + 5001ull) / 1000ull), t.uptimeSeconds());
}

// ---------------------------------------------------------------- services

void test_sensor_manager_and_air_quality() {
    MockSensor mock("mock", "temperature,humidity,co2,surfaceTemp", 1000);
    TEST_ASSERT_TRUE(mock.initialize());

    SensorManager sensors(5000, 3);
    TEST_ASSERT_TRUE(sensors.add(&mock));
    TEST_ASSERT_EQUAL_UINT8(1, sensors.poll(0));   // first poll reads immediately
    TEST_ASSERT_EQUAL_UINT8(0, sensors.poll(500)); // interval not elapsed
    TEST_ASSERT_EQUAL_UINT8(1, sensors.poll(1000));

    Measurements m;
    sensors.collect(m, 1000);
    TEST_ASSERT_TRUE(m[kTemperature].isValid());
    TEST_ASSERT_TRUE(m[kCo2].isValid());
    TEST_ASSERT_TRUE(m[kPressure].isInvalid()); // not provided by this mock

    sensors.collect(m, 1000 + 3001); // older than 3 intervals -> stale
    TEST_ASSERT_TRUE(m[kTemperature].status == MetricStatus::Stale);

    AppConfig config;
    AirQualityService aq(config.thresholds);
    Measurements in;
    in[kTemperature].set(20.0f, MetricStatus::Valid);
    in[kHumidity].set(85.0f, MetricStatus::Valid);
    in[kCo2].set(1500.0f, MetricStatus::Valid);
    in[kSurfaceTemp].set(10.0f, MetricStatus::Valid);

    DerivedMetrics d = aq.compute(in, 0);
    TEST_ASSERT_TRUE(d.dewPoint.isValid());
    TEST_ASSERT_EQUAL_FLOAT(2.0f, d.ventilation.value);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, d.moldRisk.value); // just started
    TEST_ASSERT_EQUAL_FLOAT(2.0f, d.condensationRisk.value);

    d = aq.compute(in, 7u * 3600000u); // 7 hours later, still humid
    TEST_ASSERT_EQUAL_FLOAT(2.0f, d.moldRisk.value);

    Warning w[8];
    const uint8_t n = aq.warnings(in, d, w, 8);
    TEST_ASSERT_TRUE(n >= 4);
    TEST_ASSERT_EQUAL_STRING("HIGH_HUMIDITY", w[0].code);

    // Missing inputs -> derived metrics invalid, no crash.
    Measurements none;
    DerivedMetrics dn = aq.compute(none, 0);
    TEST_ASSERT_TRUE(dn.dewPoint.isInvalid());
    TEST_ASSERT_TRUE(dn.condensationRisk.isInvalid());
}

// ---------------------------------------------------------------- remote

static RemoteSensorRegistry::Reading reading(const char* name, float value, const char* unit) {
    RemoteSensorRegistry::Reading r;
    strncpy(r.name, name, sizeof(r.name) - 1);
    r.name[sizeof(r.name) - 1] = '\0';
    strncpy(r.unit, unit, sizeof(r.unit) - 1);
    r.unit[sizeof(r.unit) - 1] = '\0';
    r.value = value;
    return r;
}

void test_remote_validation() {
    TEST_ASSERT_TRUE(RemoteSensorRegistry::isValidId("balcone-1.esp_32"));
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidId(""));
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidId("con spazio"));
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidId("<script>"));
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidId("abcdefghijklmnopqrstuvwx")); // 24 chars
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidId(nullptr));

    TEST_ASSERT_TRUE(RemoteSensorRegistry::isValidName("Temperatura esterna"));
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidName(""));
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidName("a\nb"));
    TEST_ASSERT_TRUE(RemoteSensorRegistry::isValidUnit(""));
    TEST_ASSERT_TRUE(RemoteSensorRegistry::isValidUnit("\xC2\xB0" "C")); // °C
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidUnit("unita-troppo-lunga"));
    TEST_ASSERT_FALSE(RemoteSensorRegistry::isValidUnit(nullptr));
}

void test_remote_registry() {
    RemoteSensorRegistry reg(3);
    RemoteSensorRegistry::Reading r[2] = {reading("Temp", 12.5f, "C"), reading("Lux", 300.0f, "lux")};

    TEST_ASSERT_TRUE(reg.update("balcone", r, 2, 10000, 0) == RemoteSensorRegistry::UpdateResult::Ok);
    TEST_ASSERT_EQUAL_UINT8(1, reg.deviceCount());
    const RemoteSensorRegistry::Device* d = reg.deviceAt(0);
    TEST_ASSERT_NOT_NULL(d);
    TEST_ASSERT_EQUAL_STRING("balcone", d->id);
    TEST_ASSERT_EQUAL_UINT8(2, d->count);
    TEST_ASSERT_EQUAL_FLOAT(300.0f, d->readings[1].value);

    // Fresh, then stale after 3 intervals.
    TEST_ASSERT_TRUE(reg.statusOf(*d, 30000) == MetricStatus::Valid);
    TEST_ASSERT_TRUE(reg.statusOf(*d, 30001) == MetricStatus::Stale);

    // A new post replaces the whole value set.
    TEST_ASSERT_TRUE(reg.update("balcone", r, 1, 10000, 31000) == RemoteSensorRegistry::UpdateResult::Ok);
    TEST_ASSERT_EQUAL_UINT8(1, reg.deviceCount());
    TEST_ASSERT_EQUAL_UINT8(1, reg.deviceAt(0)->count);
    TEST_ASSERT_EQUAL_UINT32(2, reg.deviceAt(0)->updates);

    // Invalid inputs are rejected without side effects.
    RemoteSensorRegistry::Reading bad = reading("x", NAN, "");
    TEST_ASSERT_TRUE(reg.update("other", &bad, 1, 0, 0) == RemoteSensorRegistry::UpdateResult::Invalid);
    TEST_ASSERT_TRUE(reg.update("bad id", r, 1, 0, 0) == RemoteSensorRegistry::UpdateResult::Invalid);
    TEST_ASSERT_TRUE(reg.update("other", r, 0, 0, 0) == RemoteSensorRegistry::UpdateResult::Invalid);
    TEST_ASSERT_EQUAL_UINT8(1, reg.deviceCount());

    // Interval clamped and defaulted.
    TEST_ASSERT_TRUE(reg.update("fast", r, 1, 1, 0) == RemoteSensorRegistry::UpdateResult::Ok);
    TEST_ASSERT_EQUAL_UINT32(RemoteSensorRegistry::kMinIntervalMs, reg.deviceAt(1)->intervalMs);

    // Full registry; a silent device expires and frees its slot.
    char id[8];
    for (uint8_t i = 0; i < RemoteSensorRegistry::kMaxDevices - 2; ++i) {
        snprintf(id, sizeof(id), "dev%u", (unsigned)i);
        TEST_ASSERT_TRUE(reg.update(id, r, 1, 0, 31000) == RemoteSensorRegistry::UpdateResult::Ok);
    }
    TEST_ASSERT_EQUAL_UINT8(RemoteSensorRegistry::kMaxDevices, reg.deviceCount());
    TEST_ASSERT_TRUE(reg.update("late", r, 1, 0, 32000) == RemoteSensorRegistry::UpdateResult::Full);

    // "fast" (posted at t=0) expires after 1 h; the others were posted at
    // t=31000, so they are still kept.
    const uint32_t later = RemoteSensorRegistry::kMinExpireMs + 1000;
    TEST_ASSERT_TRUE(reg.update("late", r, 1, 0, later) == RemoteSensorRegistry::UpdateResult::Ok);
    TEST_ASSERT_EQUAL_UINT8(RemoteSensorRegistry::kMaxDevices, reg.deviceCount());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_dew_point);
    RUN_TEST(test_absolute_humidity);
    RUN_TEST(test_indicators);
    RUN_TEST(test_thresholds_defaults);
    RUN_TEST(test_invalid_values);
    RUN_TEST(test_metric_mask_parsing);
    RUN_TEST(test_ring_buffer_overwrite);
    RUN_TEST(test_statistics);
    RUN_TEST(test_history_aggregation);
    RUN_TEST(test_millis_rollover);
    RUN_TEST(test_sensor_manager_and_air_quality);
    RUN_TEST(test_remote_validation);
    RUN_TEST(test_remote_registry);
    return UNITY_END();
}
