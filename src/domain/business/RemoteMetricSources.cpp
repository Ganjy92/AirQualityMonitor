#include "RemoteMetricSources.h"

#include <string.h>

namespace airmonitor::domain::business {

namespace {
const uint8_t kPromotable[RemoteMetricSources::kCount] = {kSurfaceTemperature, kSurfaceHumidity};
} // namespace

uint8_t RemoteMetricSources::metricAt(uint8_t index) {
    return index < kCount ? kPromotable[index] : kMetricCount;
}

int RemoteMetricSources::slotOf(uint8_t metric) {
    for (uint8_t i = 0; i < kCount; ++i) {
        if (kPromotable[i] == metric) return i;
    }
    return -1;
}

const char* RemoteMetricSources::deviceFor(uint8_t metric) const {
    const int s = slotOf(metric);
    return s < 0 ? "" : mDevice[s];
}

bool RemoteMetricSources::set(uint8_t metric, const char* deviceId) {
    const int s = slotOf(metric);
    if (s < 0 || !RemoteSensorRegistry::isValidId(deviceId)) return false;
    strncpy(mDevice[s], deviceId, sizeof(mDevice[s]) - 1);
    mDevice[s][sizeof(mDevice[s]) - 1] = '\0';
    return true;
}

void RemoteMetricSources::clear(uint8_t metric) {
    const int s = slotOf(metric);
    if (s >= 0) mDevice[s][0] = '\0';
}

void RemoteMetricSources::apply(const RemoteSensorRegistry& registry, Measurements& out, uint32_t nowMs) const {
    for (uint8_t i = 0; i < kCount; ++i) {
        if (mDevice[i][0] == '\0') continue;
        const uint8_t metric = kPromotable[i];
        MetricValue& v = out[metric];
        v.unit = metricInfo(metric).unit;

        const RemoteSensorRegistry::Device* d = registry.findDevice(mDevice[i]);
        const RemoteSensorRegistry::Reading* r = d ? RemoteSensorRegistry::taggedReading(*d, metric) : nullptr;
        if (r == nullptr) {
            v.set(0.0f, MetricStatus::Invalid);
        } else {
            v.set(r->value, registry.statusOf(*d, nowMs));
        }
    }
}

} // namespace airmonitor::domain::business
