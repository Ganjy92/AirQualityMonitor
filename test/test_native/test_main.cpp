// Host unit tests (pio test -e native). Pure logic only, no Arduino.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include <string>

#include "AppConfig.h"
#include "domain/business/AirQualityService.h"
#include "domain/business/Business.h"
#include "domain/business/DerivedMetrics.h"
#include "domain/business/HistoryService.h"
#include "domain/business/Measurements.h"
#include "domain/business/MetricValue.h"
#include "domain/business/RemoteMetricSources.h"
#include "domain/business/RemoteSensorRegistry.h"
#include "domain/business/SnapshotService.h"
#include "platform/MetricSourcesJson.h"
#include "platform/TimeService.h"
#include "sensors/MockSensor.h"
#include "sensors/SensorManager.h"
#include "server/JsonMapper.h"
#include "provisioning/Credentials.h"
#include "provisioning/CredentialsJson.h"
#include "provisioning/LongPressDetector.h"
#include "provisioning/PendingConnection.h"

using namespace airmonitor;
using namespace airmonitor::domain::business;
namespace dto = airmonitor::domain::services;
namespace json = airmonitor::server::json;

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
    MockSensor mock("mock", "temperature,humidity,co2,surfaceTemperature", 1000);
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
    in[kSurfaceTemperature].set(10.0f, MetricStatus::Valid);

    DerivedMetrics d = aq.compute(in, 0);
    TEST_ASSERT_TRUE(d.dewPoint.isValid());
    TEST_ASSERT_EQUAL_FLOAT(2.0f, d.ventilation.value);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, d.moldRisk.value); // just started
    TEST_ASSERT_EQUAL_FLOAT(2.0f, d.condensationRisk.value);

    d = aq.compute(in, 7u * 3600000u); // 7 hours later, still humid
    TEST_ASSERT_EQUAL_FLOAT(2.0f, d.moldRisk.value);
    // Inputs of the mold risk, shown on the dashboard.
    TEST_ASSERT_EQUAL_FLOAT(config.thresholds.moldSurfaceHumidity, d.moldThreshold);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, d.moldHumidity); // wall below dew point: capped
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 7.0f, d.moldHoursAbove);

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

// ---------------------------------------------------------------- business

// IPlatform fake: controllable clock, fixed system values.
class FakePlatform : public IPlatform {
  public:
    uint32_t now = 0;
    uint32_t nowMs() const override { return now; }
    uint32_t unixTime() const override { return 1800000000u; }
    bool timeSynced() const override { return true; }
    uint32_t uptimeSeconds() const override { return now / 1000u; }
    uint32_t freeHeap() const override { return 20000; }
    uint8_t heapFragmentation() const override { return 5; }
    void resetReason(char* buf, size_t size) const override { snprintf(buf, size, "Power On"); }
    uint32_t freeStorage() const override { return 1000; }
    NetworkInfo network() const override {
        NetworkInfo n;
        n.connected = true;
        snprintf(n.ip, sizeof(n.ip), "10.0.0.2");
        return n;
    }
};

// IMetricSourceStore fake: remembers the last save, can be made to fail.
class FakeSourceStore : public IMetricSourceStore {
  public:
    bool fail = false;
    int saves = 0;
    RemoteMetricSources saved;
    bool save(const RemoteMetricSources& s) override {
        if (fail) return false;
        ++saves;
        saved = s;
        return true;
    }
};

// Everything Business needs, wired as in main.cpp.
struct BusinessFixture {
    AppConfig config;
    SensorManager sensors{5000, 3};
    MockSensor mock{"mock", "temperature,humidity", 1000};
    HistoryService history{288};
    AirQualityService airQuality{config.thresholds};
    RemoteSensorRegistry remote{3};
    RemoteMetricSources sources;
    FakeSourceStore sourceStore;
    SnapshotService snapshot{sensors, airQuality, remote, sources};
    FakePlatform platform;
    Business business{config, sensors, snapshot, history, remote, sources, sourceStore, platform};

    BusinessFixture() {
        mock.initialize();
        sensors.add(&mock);
        sensors.poll(0);
        snapshot.update(0);
    }
};

static dto::RemotePostRequestDto validRequest() {
    dto::RemotePostRequestDto r;
    r.device = "balcone";
    r.sensorsIsArray = true;
    r.sensorsInPayload = 1;
    r.count = 1;
    r.sensors[0].name = "Temperatura";
    r.sensors[0].unit = "C";
    r.sensors[0].hasValue = true;
    r.sensors[0].value = 12.5f;
    return r;
}

void test_business_post_remote_validation() {
    BusinessFixture f;

    dto::RemotePostResultDto ok = f.business.postRemote(validRequest());
    TEST_ASSERT_TRUE(ok.status == dto::RemotePostStatus::Ok);
    TEST_ASSERT_EQUAL_STRING("balcone", ok.device);
    TEST_ASSERT_EQUAL_UINT8(1, ok.accepted);

    dto::RemotePostRequestDto r = validRequest();
    r.device = "bad id!";
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = validRequest();
    r.device = nullptr;
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = validRequest();
    r.hasInterval = true;
    r.intervalIsNumber = true;
    r.intervalSeconds = -5.0f;
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = validRequest();
    r.hasInterval = true;
    r.intervalIsNumber = false; // e.g. "interval": "60"
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = validRequest();
    r.sensorsIsArray = false;
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = validRequest();
    r.sensorsInPayload = 9; // more than 8 items in the payload
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = validRequest();
    r.sensors[0].unit = nullptr; // unit missing
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = validRequest();
    r.sensors[0].hasValue = false; // value missing or not a number
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = validRequest();
    r.sensors[0].name = "nome-decisamente-troppo-lungo";
    dto::RemotePostResultDto bad = f.business.postRemote(r);
    TEST_ASSERT_TRUE(bad.status == dto::RemotePostStatus::Invalid);
    TEST_ASSERT_TRUE(strlen(bad.error) > 0);

    // Huge interval: clamped, no overflow.
    r = validRequest();
    r.hasInterval = true;
    r.intervalIsNumber = true;
    r.intervalSeconds = 1e9f;
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Ok);
    TEST_ASSERT_EQUAL_UINT32(RemoteSensorRegistry::kMaxIntervalMs, f.remote.deviceAt(0)->intervalMs);

    // Registry full -> Full.
    char ids[RemoteSensorRegistry::kMaxDevices][8];
    for (uint8_t i = 0; i < RemoteSensorRegistry::kMaxDevices - 1; ++i) {
        snprintf(ids[i], sizeof(ids[i]), "dev%u", (unsigned)i);
        r = validRequest();
        r.device = ids[i];
        TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Ok);
    }
    r = validRequest();
    r.device = "onemore";
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Full);
}

void test_business_queries() {
    BusinessFixture f;
    f.business.postRemote(validRequest());

    // Local sensors first, then remote devices flagged as remote.
    uint8_t local = 0, remote = 0;
    f.business.getSensors([&](const dto::SensorDto& s) {
        if (s.remote) {
            ++remote;
            TEST_ASSERT_EQUAL_STRING("balcone", s.name);
            TEST_ASSERT_EQUAL_STRING("Temperatura", s.metrics);
        } else {
            ++local;
            TEST_ASSERT_EQUAL_UINT8(0, remote);
        }
    });
    TEST_ASSERT_EQUAL_UINT8(1, local);
    TEST_ASSERT_EQUAL_UINT8(1, remote);

    uint8_t devices = 0;
    f.business.getRemote([&](const dto::RemoteDeviceDto& d) {
        ++devices;
        TEST_ASSERT_EQUAL_STRING("valid", d.status);
        TEST_ASSERT_EQUAL_UINT8(1, d.count);
        TEST_ASSERT_EQUAL_FLOAT(12.5f, d.sensors[0].value);
    });
    TEST_ASSERT_EQUAL_UINT8(1, devices);

    // Current: the mock provides temperature + humidity, plus 6 derived.
    dto::CurrentDto cur = f.business.getCurrent();
    TEST_ASSERT_EQUAL_UINT8(2 + 6, cur.metricCount);
    TEST_ASSERT_EQUAL_STRING("temperature", cur.metrics[0].key);
    TEST_ASSERT_TRUE(cur.simulated);

    dto::StatusDto st = f.business.getStatus();
    TEST_ASSERT_EQUAL_STRING("10.0.0.2", st.ip);
    TEST_ASSERT_EQUAL_UINT8(1, st.remoteDeviceCount);
    TEST_ASSERT_EQUAL_STRING("Power On", st.resetReason);

    // Hours: 0 or out of range -> configured history length.
    TEST_ASSERT_EQUAL_UINT32(f.config.historyHours, f.business.getStatistics(0).hours);
    TEST_ASSERT_EQUAL_UINT32(f.config.historyHours, f.business.getStatistics(1000).hours);
    TEST_ASSERT_EQUAL_UINT32(6, f.business.getStatistics(6).hours);
}

// Collects what the business pushes to an IHistoryWriter.
class RecordingHistoryWriter : public dto::IHistoryWriter {
  public:
    dto::HistoryInfoDto info;
    int samples = 0;
    bool began = false, ended = false;
    void begin(const dto::HistoryInfoDto& i) override { info = i; began = true; }
    void sample(const dto::HistorySampleDto&) override { ++samples; }
    void end() override { ended = true; }
};

void test_business_history() {
    BusinessFixture f;
    f.history.accumulate(f.snapshot.current().raw);
    f.history.commit(1000);
    f.history.accumulate(f.snapshot.current().raw);
    f.history.commit(1300);

    RecordingHistoryWriter w;
    f.business.getHistory(0, w);
    TEST_ASSERT_TRUE(w.began && w.ended);
    TEST_ASSERT_EQUAL_UINT32(f.config.historyHours, w.info.hours);
    TEST_ASSERT_EQUAL_UINT32(f.config.historyResolutionMinutes, w.info.resolutionMinutes);
    TEST_ASSERT_EQUAL_INT(2, w.samples);
}

// ---------------------------------------------------------------- JSON mapper

void test_json_read_remote_post() {
    JsonDocument doc;
    dto::RemotePostRequestDto r;
    const char* error = "";

    const char* ok = "{\"device\":\"balcone\",\"interval\":30,"
                     "\"sensors\":[{\"name\":\"Luce\",\"value\":320,\"unit\":\"lux\"}]}";
    TEST_ASSERT_TRUE(json::readRemotePost(ok, strlen(ok), doc, r, error));
    TEST_ASSERT_EQUAL_STRING("balcone", r.device);
    TEST_ASSERT_TRUE(r.hasInterval && r.intervalIsNumber);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, r.intervalSeconds);
    TEST_ASSERT_TRUE(r.sensorsIsArray);
    TEST_ASSERT_EQUAL_UINT8(1, r.count);
    TEST_ASSERT_EQUAL_STRING("lux", r.sensors[0].unit);
    TEST_ASSERT_TRUE(r.sensors[0].hasValue);
    TEST_ASSERT_EQUAL_FLOAT(320.0f, r.sensors[0].value);

    const char* broken = "{\"device\":";
    TEST_ASSERT_FALSE(json::readRemotePost(broken, strlen(broken), doc, r, error));

    const char* array = "[1,2,3]";
    TEST_ASSERT_FALSE(json::readRemotePost(array, strlen(array), doc, r, error));

    // Wrong types are reported to the business layer, not rejected here.
    const char* types = "{\"device\":5,\"interval\":\"60\",\"sensors\":[{\"name\":\"x\",\"value\":\"1\"}]}";
    TEST_ASSERT_TRUE(json::readRemotePost(types, strlen(types), doc, r, error));
    TEST_ASSERT_NULL(r.device);
    TEST_ASSERT_TRUE(r.hasInterval);
    TEST_ASSERT_FALSE(r.intervalIsNumber);
    TEST_ASSERT_FALSE(r.sensors[0].hasValue);
    TEST_ASSERT_NULL(r.sensors[0].unit);
}

void test_json_write() {
    dto::CurrentDto cur;
    cur.timestamp = 42;
    cur.metricCount = 2;
    cur.metrics[0].key = "temperature";
    cur.metrics[0].hasValue = true;
    cur.metrics[0].value = 21.456f;
    cur.metrics[0].unit = "C";
    cur.metrics[0].status = "valid";
    cur.metrics[1].key = "ventilation";
    cur.metrics[1].hasValue = false;

    JsonDocument doc;
    json::write(cur, doc);
    TEST_ASSERT_EQUAL_UINT32(42, doc["timestamp"].as<uint32_t>());
    TEST_ASSERT_EQUAL_FLOAT(21.46f, doc["metrics"]["temperature"]["value"].as<float>()); // rounded
    TEST_ASSERT_TRUE(doc["metrics"]["ventilation"]["value"].isNull());
    TEST_ASSERT_EQUAL_STRING("invalid", doc["metrics"]["ventilation"]["status"].as<const char*>());

    dto::RemotePostResultDto res;
    res.status = dto::RemotePostStatus::Invalid;
    res.error = "boom";
    JsonDocument err;
    json::write(res, err);
    TEST_ASSERT_EQUAL_STRING("boom", err["error"].as<const char*>());

    dto::HistorySampleDto s;
    s.timestamp = 7;
    s.count = 1;
    s.values[0].key = "humidity";
    s.values[0].value = 50.0f;
    char buf[64];
    const size_t n = json::writeHistorySample(s, buf, sizeof(buf));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("{\"timestamp\":7,\"humidity\":50}", buf);
    TEST_ASSERT_EQUAL_UINT32(0, json::writeHistorySample(s, buf, 8)); // too small
}


// ---------------------------------------------------------------- provisioning

namespace prov = airmonitor::provisioning;

static prov::Credentials validCredentials() {
    prov::Credentials c;
    prov::copyField(c.ssid, sizeof(c.ssid), "CasaWiFi");
    prov::copyField(c.password, sizeof(c.password), "password123");
    prov::copyField(c.hostname, sizeof(c.hostname), "airmonitor");
    prov::copyField(c.deviceName, sizeof(c.deviceName), "Soggiorno");
    return c;
}

static bool isValid(prov::Credentials c, const char* expectedField = nullptr) {
    const char* field = nullptr;
    const char* error = "";
    const bool ok = prov::validate(c, field, error);
    if (!ok && expectedField != nullptr) TEST_ASSERT_EQUAL_STRING(expectedField, field);
    return ok;
}

void test_credentials_validation() {
    TEST_ASSERT_TRUE(isValid(validCredentials()));

    // Open network: empty password is fine; 1-7 characters is not.
    prov::Credentials c = validCredentials();
    c.password[0] = '\0';
    TEST_ASSERT_TRUE(isValid(c));
    prov::copyField(c.password, sizeof(c.password), "short");
    TEST_ASSERT_FALSE(isValid(c, "password"));
    prov::copyField(c.password, sizeof(c.password), std::string(63, 'x').c_str());
    TEST_ASSERT_TRUE(isValid(c));

    c = validCredentials();
    c.ssid[0] = '\0';
    TEST_ASSERT_FALSE(isValid(c, "ssid"));

    // Hostname: normalized to lowercase, letters/digits/'-' only, no '-' at the ends.
    c = validCredentials();
    prov::copyField(c.hostname, sizeof(c.hostname), "Air-Monitor2");
    const char* field = nullptr;
    const char* error = "";
    TEST_ASSERT_TRUE(prov::validate(c, field, error));
    TEST_ASSERT_EQUAL_STRING("air-monitor2", c.hostname);
    const char* badHosts[] = {"", "-air", "air-", "air monitor", "air.local", "air_monitor"};
    for (const char* h : badHosts) {
        c = validCredentials();
        prov::copyField(c.hostname, sizeof(c.hostname), h);
        TEST_ASSERT_FALSE_MESSAGE(isValid(c, "hostname"), h);
    }

    // Device name: required, UTF-8 allowed, no control characters.
    c = validCredentials();
    prov::copyField(c.deviceName, sizeof(c.deviceName), "Cantina \xC2\xB0" "C");
    TEST_ASSERT_TRUE(isValid(c));
    c.deviceName[0] = '\0';
    TEST_ASSERT_FALSE(isValid(c, "deviceName"));
    prov::copyField(c.deviceName, sizeof(c.deviceName), "a\nb");
    TEST_ASSERT_FALSE(isValid(c, "deviceName"));

    // API key: optional, printable ASCII without spaces.
    c = validCredentials();
    prov::copyField(c.apiKey, sizeof(c.apiKey), "0123abcdEF-_.");
    TEST_ASSERT_TRUE(isValid(c));
    prov::copyField(c.apiKey, sizeof(c.apiKey), "with space");
    TEST_ASSERT_FALSE(isValid(c, "apiKey"));

    // Standalone (access point): network name required, password 8-63
    // characters (the device's own network is never open).
    c = validCredentials();
    c.mode = prov::Credentials::Mode::AccessPoint;
    TEST_ASSERT_TRUE(isValid(c));
    c.password[0] = '\0';
    TEST_ASSERT_FALSE(isValid(c, "password"));
    prov::copyField(c.password, sizeof(c.password), "short");
    TEST_ASSERT_FALSE(isValid(c, "password"));
    prov::copyField(c.password, sizeof(c.password), "password123");
    c.ssid[0] = '\0';
    TEST_ASSERT_FALSE(isValid(c, "ssid"));
    prov::copyField(c.ssid, sizeof(c.ssid), "Air\tMonitor");
    TEST_ASSERT_FALSE(isValid(c, "ssid"));

    // copyField truncates and reports it.
    char small[4];
    TEST_ASSERT_TRUE(prov::copyField(small, sizeof(small), "abc"));
    TEST_ASSERT_FALSE(prov::copyField(small, sizeof(small), "abcd"));
    TEST_ASSERT_EQUAL_STRING("abc", small);
}

void test_credentials_json() {
    prov::Credentials c = validCredentials();
    prov::copyField(c.password, sizeof(c.password), "p\"a\\ss word!");
    prov::copyField(c.apiKey, sizeof(c.apiKey), "key-1");

    char buf[512];
    const size_t len = prov::json::write(c, buf, sizeof(buf));
    TEST_ASSERT_TRUE(len > 0);
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"v\":1"));

    prov::Credentials back;
    const char* error = "";
    TEST_ASSERT_TRUE(prov::json::read(buf, len, back, error));
    TEST_ASSERT_EQUAL_STRING(c.ssid, back.ssid);
    TEST_ASSERT_EQUAL_STRING(c.password, back.password);
    TEST_ASSERT_EQUAL_STRING(c.hostname, back.hostname);
    TEST_ASSERT_EQUAL_STRING(c.deviceName, back.deviceName);
    TEST_ASSERT_EQUAL_STRING(c.apiKey, back.apiKey);

    // Too small a buffer: nothing written.
    TEST_ASSERT_EQUAL(0, prov::json::write(c, buf, 20));

    // Missing fields read as "", wrong types and too long strings fail.
    const char* partial = "{\"ssid\":\"x\"}";
    TEST_ASSERT_TRUE(prov::json::read(partial, strlen(partial), back, error));
    TEST_ASSERT_EQUAL_STRING("", back.password);
    const char* wrongType = "{\"ssid\":5}";
    TEST_ASSERT_FALSE(prov::json::read(wrongType, strlen(wrongType), back, error));
    const std::string longSsid = "{\"ssid\":\"" + std::string(33, 'a') + "\"}";
    TEST_ASSERT_FALSE(prov::json::read(longSsid.c_str(), longSsid.size(), back, error));
    TEST_ASSERT_FALSE(prov::json::read("not json", 8, back, error));
    TEST_ASSERT_FALSE(prov::json::read("[1]", 3, back, error));
}

void test_long_press_detector() {
    using Event = prov::LongPressDetector::Event;
    prov::LongPressDetector d(5000, 50);

    TEST_ASSERT_TRUE(d.update(false, 0) == Event::None);

    // Bounces shorter than the debounce time are ignored.
    TEST_ASSERT_TRUE(d.update(true, 100) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 120) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 400) == Event::None);

    // Press, release before 5 s: no long press.
    TEST_ASSERT_TRUE(d.update(true, 1000) == Event::None);
    TEST_ASSERT_TRUE(d.update(true, 1050) == Event::Pressed);
    TEST_ASSERT_TRUE(d.update(true, 5900) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 5950) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 6000) == Event::Released);

    // Held: the long press fires once, 5 s after the press began.
    TEST_ASSERT_TRUE(d.update(true, 10000) == Event::None);
    TEST_ASSERT_TRUE(d.update(true, 10050) == Event::Pressed);
    TEST_ASSERT_TRUE(d.update(true, 14999) == Event::None);
    TEST_ASSERT_TRUE(d.update(true, 15000) == Event::LongPress);
    TEST_ASSERT_TRUE(d.update(true, 20000) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 21000) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 21050) == Event::Released);

    // millis() rollover while held.
    prov::LongPressDetector r(5000, 50);
    TEST_ASSERT_TRUE(r.update(true, 0xFFFFF000u) == Event::None);
    TEST_ASSERT_TRUE(r.update(true, 0xFFFFF040u) == Event::Pressed);
    TEST_ASSERT_TRUE(r.update(true, 0x00000100u) == Event::None);
    TEST_ASSERT_TRUE(r.update(true, 0x00000388u) == Event::LongPress);
}


void test_pending_connection() {
    using Link = prov::PendingConnection::Link;
    using Result = prov::PendingConnection::Result;

    // Not started: nothing happens.
    prov::PendingConnection idle(30000);
    TEST_ASSERT_TRUE(idle.update(Link::Connected, 100) == Result::Wait);

    // Connects within the time: confirmed once.
    prov::PendingConnection ok(30000);
    ok.start(1000);
    TEST_ASSERT_TRUE(ok.update(Link::Connecting, 5000) == Result::Wait);
    TEST_ASSERT_TRUE(ok.update(Link::Connected, 8000) == Result::Confirmed);
    TEST_ASSERT_TRUE(ok.update(Link::Connected, 9000) == Result::Wait);

    // Wrong password: fails at once.
    prov::PendingConnection pwd(30000);
    pwd.start(0);
    TEST_ASSERT_TRUE(pwd.update(Link::WrongPassword, 2000) == Result::Failed);
    TEST_ASSERT_EQUAL_STRING("password errata", pwd.reason());
    TEST_ASSERT_TRUE(pwd.update(Link::WrongPassword, 3000) == Result::Wait);

    // Network not found, then back to "connecting" while retrying: the
    // timeout reports the last real problem.
    prov::PendingConnection noNet(30000);
    noNet.start(0);
    TEST_ASSERT_TRUE(noNet.update(Link::NoNetwork, 5000) == Result::Wait);
    TEST_ASSERT_TRUE(noNet.update(Link::Connecting, 29999) == Result::Wait);
    TEST_ASSERT_TRUE(noNet.update(Link::Connecting, 30000) == Result::Failed);
    TEST_ASSERT_NOT_NULL(strstr(noNet.reason(), "rete non trovata"));

    // No answer at all.
    prov::PendingConnection silent(30000);
    silent.start(0xFFFFF000u); // across the millis() rollover
    TEST_ASSERT_TRUE(silent.update(Link::Connecting, 0x00005000u) == Result::Wait);
    TEST_ASSERT_TRUE(silent.update(Link::Connecting, 0x00006530u) == Result::Failed);
    TEST_ASSERT_EQUAL_STRING("nessuna risposta dalla rete", silent.reason());

    // Refused.
    prov::PendingConnection refused(1000);
    refused.start(0);
    refused.update(Link::Refused, 500);
    TEST_ASSERT_TRUE(refused.update(Link::Connecting, 1000) == Result::Failed);
    TEST_ASSERT_NOT_NULL(strstr(refused.reason(), "rifiutata"));
}

void test_credentials_status_json() {
    using Status = prov::Credentials::Status;
    prov::Credentials c = validCredentials();
    char buf[700];
    prov::Credentials back;
    const char* error = "";

    // Default and round trip of each status, with the error text.
    TEST_ASSERT_TRUE(c.status == Status::Confirmed);
    c.status = Status::Pending;
    size_t len = prov::json::write(c, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"status\":\"pending\""));
    TEST_ASSERT_TRUE(prov::json::read(buf, len, back, error));
    TEST_ASSERT_TRUE(back.status == Status::Pending);

    c.status = Status::Failed;
    prov::copyField(c.lastError, sizeof(c.lastError), "password errata");
    len = prov::json::write(c, buf, sizeof(buf));
    TEST_ASSERT_TRUE(prov::json::read(buf, len, back, error));
    TEST_ASSERT_TRUE(back.status == Status::Failed);
    TEST_ASSERT_EQUAL_STRING("password errata", back.lastError);

    // Credentials saved by older firmware (no "status", no "mode"):
    // confirmed, station.
    const char* old = "{\"v\":1,\"ssid\":\"x\"}";
    TEST_ASSERT_TRUE(prov::json::read(old, strlen(old), back, error));
    TEST_ASSERT_TRUE(back.status == Status::Confirmed);
    TEST_ASSERT_TRUE(back.mode == prov::Credentials::Mode::Station);
    TEST_ASSERT_EQUAL_STRING("", back.lastError);

    // Mode round trip; anything but "ap" reads as station; not a string fails.
    c = validCredentials();
    c.mode = prov::Credentials::Mode::AccessPoint;
    len = prov::json::write(c, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"mode\":\"ap\""));
    TEST_ASSERT_TRUE(prov::json::read(buf, len, back, error));
    TEST_ASSERT_TRUE(back.mode == prov::Credentials::Mode::AccessPoint);
    const char* odd = "{\"mode\":\"mesh\",\"ssid\":\"x\"}";
    TEST_ASSERT_TRUE(prov::json::read(odd, strlen(odd), back, error));
    TEST_ASSERT_TRUE(back.mode == prov::Credentials::Mode::Station);
    const char* badMode = "{\"mode\":1,\"ssid\":\"x\"}";
    TEST_ASSERT_FALSE(prov::json::read(badMode, strlen(badMode), back, error));
}

// ---------------------------------------------------------------- wall surface

void test_surface_humidity_formula() {
    // Same temperature: same relative humidity.
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, metrics::surfaceRelativeHumidity(20.0f, 60.0f, 20.0f));
    // 20 C / 60 % air on a 14 C wall: about 87 % at the surface.
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 87.0f, metrics::surfaceRelativeHumidity(20.0f, 60.0f, 14.0f));
    // Wall below the dew point: capped at 100 %.
    TEST_ASSERT_EQUAL_FLOAT(100.0f, metrics::surfaceRelativeHumidity(20.0f, 60.0f, 5.0f));
}

void test_mold_risk_basis() {
    AppConfig config;
    AirQualityService aq(config.thresholds);

    // Room air only: 60 % is below the room threshold.
    Measurements in;
    in[kTemperature].set(20.0f, MetricStatus::Valid);
    in[kHumidity].set(60.0f, MetricStatus::Valid);
    DerivedMetrics d = aq.compute(in, 0);
    TEST_ASSERT_TRUE(d.moldRiskBasis == MoldRiskBasis::Room);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, d.moldRisk.value);
    TEST_ASSERT_TRUE(d.calculatedSurfaceHumidity.isInvalid());

    // Cold wall: about 87 % at the surface, above the 80 % surface threshold.
    in[kSurfaceTemperature].set(14.0f, MetricStatus::Valid);
    d = aq.compute(in, 1000);
    TEST_ASSERT_TRUE(d.moldRiskBasis == MoldRiskBasis::SurfaceCalculated);
    TEST_ASSERT_TRUE(d.calculatedSurfaceHumidity.isValid());
    TEST_ASSERT_EQUAL_FLOAT(1.0f, d.moldRisk.value); // just started
    d = aq.compute(in, 1000 + 7u * 3600000u);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, d.moldRisk.value); // persistent

    // Measured surface humidity wins; the basis change restarts the timer.
    in[kSurfaceHumidity].set(90.0f, MetricStatus::Valid);
    d = aq.compute(in, 2000 + 7u * 3600000u);
    TEST_ASSERT_TRUE(d.moldRiskBasis == MoldRiskBasis::SurfaceMeasured);
    TEST_ASSERT_TRUE(d.calculatedSurfaceHumidity.isInvalid());
    TEST_ASSERT_EQUAL_FLOAT(1.0f, d.moldRisk.value);

    // Dry wall: no risk.
    in[kSurfaceHumidity].set(70.0f, MetricStatus::Valid);
    d = aq.compute(in, 3000 + 7u * 3600000u);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, d.moldRisk.value);
    TEST_ASSERT_EQUAL_STRING("surfaceMeasured", toString(d.moldRiskBasis));
}

static RemoteSensorRegistry::Reading tagged(const char* name, float value, const char* unit, uint8_t tag) {
    RemoteSensorRegistry::Reading r = reading(name, value, unit);
    r.tag = tag;
    return r;
}

void test_remote_metric_sources() {
    TEST_ASSERT_TRUE(RemoteMetricSources::isPromotable(kSurfaceTemperature));
    TEST_ASSERT_TRUE(RemoteMetricSources::isPromotable(kSurfaceHumidity));
    TEST_ASSERT_FALSE(RemoteMetricSources::isPromotable(kTemperature));
    TEST_ASSERT_EQUAL_UINT8(kMetricCount, RemoteMetricSources::metricAt(RemoteMetricSources::kCount));

    RemoteMetricSources src;
    TEST_ASSERT_FALSE(src.isPromoted(kSurfaceTemperature));
    TEST_ASSERT_FALSE(src.set(kTemperature, "muro"));      // not promotable
    TEST_ASSERT_FALSE(src.set(kSurfaceTemperature, "a b")); // invalid id
    TEST_ASSERT_TRUE(src.set(kSurfaceTemperature, "muro"));
    TEST_ASSERT_EQUAL_STRING("muro", src.deviceFor(kSurfaceTemperature));
    TEST_ASSERT_EQUAL_STRING("", src.deviceFor(kSurfaceHumidity));

    // Promoted device not seen yet: invalid.
    RemoteSensorRegistry reg(3);
    Measurements m;
    m[kSurfaceTemperature].set(99.0f, MetricStatus::Valid); // a local value is overridden
    src.apply(reg, m, 0);
    TEST_ASSERT_TRUE(m[kSurfaceTemperature].isInvalid());

    // Device with a value tagged surfaceTemperature: valid, then stale.
    RemoteSensorRegistry::Reading r[2] = {reading("Batteria", 3.9f, "V"),
                                           tagged("Muro", 13.5f, "C", kSurfaceTemperature)};
    TEST_ASSERT_TRUE(reg.update("muro", r, 2, 60000, 0) == RemoteSensorRegistry::UpdateResult::Ok);
    src.apply(reg, m, 1000);
    TEST_ASSERT_TRUE(m[kSurfaceTemperature].isValid());
    TEST_ASSERT_EQUAL_FLOAT(13.5f, m[kSurfaceTemperature].value);
    TEST_ASSERT_EQUAL_STRING("°C", m[kSurfaceTemperature].unit);
    TEST_ASSERT_TRUE(m[kSurfaceHumidity].isInvalid()); // not promoted: untouched
    src.apply(reg, m, 4u * 60000u);
    TEST_ASSERT_TRUE(m[kSurfaceTemperature].status == MetricStatus::Stale);

    // The device stops tagging the value: invalid.
    RemoteSensorRegistry::Reading plain[1] = {reading("Muro", 13.0f, "C")};
    reg.update("muro", plain, 1, 60000, 5000);
    src.apply(reg, m, 5000);
    TEST_ASSERT_TRUE(m[kSurfaceTemperature].isInvalid());

    src.clear(kSurfaceTemperature);
    TEST_ASSERT_FALSE(src.isPromoted(kSurfaceTemperature));

    // Lookup helpers.
    TEST_ASSERT_NOT_NULL(reg.findDevice("muro"));
    TEST_ASSERT_NULL(reg.findDevice("altro"));
    TEST_ASSERT_NULL(reg.findDevice(nullptr));
}

void test_metric_sources_json() {
    RemoteMetricSources src;
    src.set(kSurfaceTemperature, "sonda-muro");
    char buf[128];
    const size_t n = platform::sourcesjson::write(src, buf, sizeof(buf));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("{\"v\":1,\"surfaceTemperature\":\"sonda-muro\",\"surfaceHumidity\":\"\"}", buf);
    TEST_ASSERT_EQUAL_UINT32(0, platform::sourcesjson::write(src, buf, 10)); // too small

    RemoteMetricSources back;
    TEST_ASSERT_TRUE(platform::sourcesjson::read(buf, n, back));
    TEST_ASSERT_EQUAL_STRING("sonda-muro", back.deviceFor(kSurfaceTemperature));
    TEST_ASSERT_FALSE(back.isPromoted(kSurfaceHumidity));

    const char* badId = "{\"v\":1,\"surfaceTemperature\":\"bad id\",\"surfaceHumidity\":\"h1\"}";
    RemoteMetricSources partial;
    TEST_ASSERT_TRUE(platform::sourcesjson::read(badId, strlen(badId), partial));
    TEST_ASSERT_FALSE(partial.isPromoted(kSurfaceTemperature));
    TEST_ASSERT_EQUAL_STRING("h1", partial.deviceFor(kSurfaceHumidity));

    RemoteMetricSources untouched;
    untouched.set(kSurfaceHumidity, "keep");
    const char* wrongVersion = "{\"v\":2}";
    TEST_ASSERT_FALSE(platform::sourcesjson::read(wrongVersion, strlen(wrongVersion), untouched));
    TEST_ASSERT_FALSE(platform::sourcesjson::read("[]", 2, untouched));
    TEST_ASSERT_EQUAL_STRING("keep", untouched.deviceFor(kSurfaceHumidity));
}

static dto::RemotePostRequestDto wallRequest() {
    dto::RemotePostRequestDto r = validRequest();
    r.device = "muro";
    r.sensorsInPayload = 2;
    r.count = 2;
    r.sensors[0].name = "Temperatura muro";
    r.sensors[0].value = 13.0f;
    r.sensors[0].tag = "surfaceTemperature";
    r.sensors[1].name = "Umidita muro";
    r.sensors[1].unit = "%";
    r.sensors[1].hasValue = true;
    r.sensors[1].value = 88.0f;
    r.sensors[1].tag = "surfaceHumidity";
    return r;
}

void test_business_remote_tags() {
    BusinessFixture f;

    TEST_ASSERT_TRUE(f.business.postRemote(wallRequest()).status == dto::RemotePostStatus::Ok);
    TEST_ASSERT_EQUAL_UINT8(kSurfaceTemperature, f.remote.deviceAt(0)->readings[0].tag);
    TEST_ASSERT_EQUAL_UINT8(kSurfaceHumidity, f.remote.deviceAt(0)->readings[1].tag);

    dto::RemotePostRequestDto r = wallRequest();
    r.sensors[1].tag = "wallTemp"; // unknown metric key
    dto::RemotePostResultDto bad = f.business.postRemote(r);
    TEST_ASSERT_TRUE(bad.status == dto::RemotePostStatus::Invalid);
    TEST_ASSERT_NOT_NULL(strstr(bad.error, "tag"));

    r = wallRequest();
    r.sensors[1].tag = "surfaceTemperature"; // same tag twice
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Invalid);

    r = wallRequest();
    r.sensors[1].tag = ""; // empty = no tag
    TEST_ASSERT_TRUE(f.business.postRemote(r).status == dto::RemotePostStatus::Ok);
    TEST_ASSERT_EQUAL_UINT8(RemoteSensorRegistry::kNoTag, f.remote.deviceAt(0)->readings[1].tag);

    // GET /remote shows the tag (metric key), none for untagged values.
    const char* tags[2] = {nullptr, nullptr};
    f.business.getRemote([&tags](const dto::RemoteDeviceDto& d) {
        tags[0] = d.sensors[0].tag;
        tags[1] = d.sensors[1].tag;
    });
    TEST_ASSERT_EQUAL_STRING("surfaceTemperature", tags[0]);
    TEST_ASSERT_NULL(tags[1]);
}

void test_business_promotions() {
    BusinessFixture f;
    f.business.postRemote(validRequest()); // "balcone": no tags
    f.business.postRemote(wallRequest());  // "muro": both tags

    dto::PromotionRequestDto req;
    req.metric = "temperature";
    req.device = "muro";
    TEST_ASSERT_TRUE(f.business.promote(req).status == dto::PromotionStatus::Invalid);
    req.metric = nullptr;
    TEST_ASSERT_TRUE(f.business.promote(req).status == dto::PromotionStatus::Invalid);
    req.metric = "surfaceTemperature";
    req.device = "nessuno";
    TEST_ASSERT_TRUE(f.business.promote(req).status == dto::PromotionStatus::NotFound);
    req.device = "balcone";
    TEST_ASSERT_TRUE(f.business.promote(req).status == dto::PromotionStatus::NotTagged);
    TEST_ASSERT_EQUAL_INT(0, f.sourceStore.saves);

    // Save failure: nothing changes.
    req.device = "muro";
    f.sourceStore.fail = true;
    TEST_ASSERT_TRUE(f.business.promote(req).status == dto::PromotionStatus::StoreFailed);
    TEST_ASSERT_FALSE(f.sources.isPromoted(kSurfaceTemperature));
    f.sourceStore.fail = false;

    TEST_ASSERT_TRUE(f.business.promote(req).status == dto::PromotionStatus::Ok);
    TEST_ASSERT_EQUAL_STRING("muro", f.sources.deviceFor(kSurfaceTemperature));
    TEST_ASSERT_EQUAL_STRING("muro", f.sourceStore.saved.deviceFor(kSurfaceTemperature));

    // Listed with the live value.
    int count = 0;
    bool sawTemp = false;
    f.business.getPromotions([&](const dto::PromotionDto& p) {
        ++count;
        if (strcmp(p.metric, "surfaceTemperature") == 0) {
            sawTemp = true;
            TEST_ASSERT_EQUAL_STRING("muro", p.device);
            TEST_ASSERT_TRUE(p.hasValue);
            TEST_ASSERT_EQUAL_FLOAT(13.0f, p.value);
            TEST_ASSERT_EQUAL_STRING("valid", p.status);
        } else {
            TEST_ASSERT_EQUAL_STRING("", p.device);
            TEST_ASSERT_FALSE(p.hasValue);
        }
    });
    TEST_ASSERT_EQUAL_INT(2, count);
    TEST_ASSERT_TRUE(sawTemp);

    // The promoted value reaches the snapshot and /current, with the basis.
    f.platform.now = 1000;
    f.sensors.poll(1000);
    f.snapshot.update(1000);
    TEST_ASSERT_EQUAL_FLOAT(13.0f, f.snapshot.current().raw[kSurfaceTemperature].value);
    dto::CurrentDto cur = f.business.getCurrent();
    bool hasSurface = false;
    bool hasCalculated = false;
    for (uint8_t i = 0; i < cur.metricCount; ++i) {
        if (strcmp(cur.metrics[i].key, "surfaceTemperature") == 0) hasSurface = true;
        if (strcmp(cur.metrics[i].key, "calculatedSurfaceHumidity") == 0) hasCalculated = true;
    }
    TEST_ASSERT_TRUE(hasSurface);
    TEST_ASSERT_TRUE(hasCalculated); // surface humidity not promoted: calculated
    TEST_ASSERT_EQUAL_STRING("surfaceCalculated", cur.moldRiskBasis);
    TEST_ASSERT_TRUE(cur.moldDetail.present);
    TEST_ASSERT_EQUAL_FLOAT(80.0f, cur.moldDetail.threshold);

    // Demote: back to the room basis.
    TEST_ASSERT_TRUE(f.business.demote("surfaceTemperature").status == dto::PromotionStatus::Ok);
    TEST_ASSERT_FALSE(f.sources.isPromoted(kSurfaceTemperature));
    TEST_ASSERT_TRUE(f.business.demote("co2").status == dto::PromotionStatus::Invalid);
    f.snapshot.update(2000);
    TEST_ASSERT_EQUAL_STRING("room", f.business.getCurrent().moldRiskBasis);
}

void test_json_tags_and_promotions() {
    JsonDocument doc;
    dto::RemotePostRequestDto r;
    const char* error = "";
    const char* body =
        "{\"device\":\"muro\",\"sensors\":[{\"name\":\"T\",\"unit\":\"C\",\"value\":12,\"tag\":\"surfaceTemperature\"},"
        "{\"name\":\"B\",\"unit\":\"V\",\"value\":3.9},{\"name\":\"X\",\"unit\":\"\",\"value\":1,\"tag\":5}]}";
    TEST_ASSERT_TRUE(json::readRemotePost(body, strlen(body), doc, r, error));
    TEST_ASSERT_EQUAL_STRING("surfaceTemperature", r.sensors[0].tag);
    TEST_ASSERT_NULL(r.sensors[1].tag);
    TEST_ASSERT_NULL(r.sensors[2].tag); // not a string: ignored

    JsonDocument pdoc;
    dto::PromotionRequestDto p;
    const char* pbody = "{\"metric\":\"surfaceHumidity\",\"device\":\"muro\"}";
    TEST_ASSERT_TRUE(json::readPromotion(pbody, strlen(pbody), pdoc, p, error));
    TEST_ASSERT_EQUAL_STRING("surfaceHumidity", p.metric);
    TEST_ASSERT_EQUAL_STRING("muro", p.device);
    TEST_ASSERT_FALSE(json::readPromotion("nope", 4, pdoc, p, error));

    // Promotion list item: null device and value when not promoted.
    JsonDocument out;
    dto::PromotionDto none;
    none.metric = "surfaceHumidity";
    none.unit = "%";
    json::write(none, out.to<JsonObject>());
    TEST_ASSERT_TRUE(out["device"].isNull());
    TEST_ASSERT_TRUE(out["value"].isNull());
    TEST_ASSERT_EQUAL_STRING("surfaceHumidity", out["metric"].as<const char*>());

    // Remote device: "tag" only on tagged values.
    dto::RemoteDeviceDto d;
    d.device = "muro";
    d.status = "valid";
    d.count = 2;
    d.sensors[0].name = "T";
    d.sensors[0].unit = "C";
    d.sensors[0].value = 12.0f;
    d.sensors[0].tag = "surfaceTemperature";
    d.sensors[1].name = "B";
    d.sensors[1].unit = "V";
    d.sensors[1].value = 3.9f;
    JsonDocument dev;
    json::write(d, dev.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("surfaceTemperature", dev["sensors"][0]["tag"].as<const char*>());
    TEST_ASSERT_FALSE(dev["sensors"][1]["tag"].is<const char*>());

    // Errors.
    JsonDocument err;
    dto::PromotionResultDto res;
    res.status = dto::PromotionStatus::NotTagged;
    res.error = "no tag";
    json::write(res, err);
    TEST_ASSERT_EQUAL_STRING("no tag", err["error"].as<const char*>());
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
    RUN_TEST(test_business_post_remote_validation);
    RUN_TEST(test_business_queries);
    RUN_TEST(test_business_history);
    RUN_TEST(test_json_read_remote_post);
    RUN_TEST(test_json_write);
    RUN_TEST(test_credentials_validation);
    RUN_TEST(test_credentials_json);
    RUN_TEST(test_long_press_detector);
    RUN_TEST(test_pending_connection);
    RUN_TEST(test_credentials_status_json);
    RUN_TEST(test_surface_humidity_formula);
    RUN_TEST(test_mold_risk_basis);
    RUN_TEST(test_remote_metric_sources);
    RUN_TEST(test_metric_sources_json);
    RUN_TEST(test_business_remote_tags);
    RUN_TEST(test_business_promotions);
    RUN_TEST(test_json_tags_and_promotions);
    return UNITY_END();
}
