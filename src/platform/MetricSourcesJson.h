#pragma once

#include <stddef.h>

#include "domain/business/RemoteMetricSources.h"

// JSON form of the promoted remote sensors, as saved in EEPROM:
//   {"v":1,"surfaceTemperature":"sonda-muro","surfaceHumidity":""}
// Depends only on ArduinoJson: unit tested on the host.
namespace airmonitor::platform::sourcesjson {

// Returns the bytes written (0 if `size` is too small).
size_t write(const domain::business::RemoteMetricSources& in, char* buf, size_t size);

// Unknown keys and invalid ids are ignored (that metric stays local).
// Returns false when the text is not a JSON object of a supported version.
bool read(const char* text, size_t length, domain::business::RemoteMetricSources& out);

} // namespace airmonitor::platform::sourcesjson
