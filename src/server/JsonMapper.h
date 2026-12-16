#pragma once

#include <ArduinoJson.h>
#include <stddef.h>

#include "domain/services/ConfigDto.h"
#include "domain/services/CurrentDto.h"
#include "domain/services/HistoryDto.h"
#include "domain/services/RemoteDto.h"
#include "domain/services/SensorDto.h"
#include "domain/services/StatisticsDto.h"
#include "domain/services/StatusDto.h"

// JsonMapper: conversion between the API DTOs and their JSON form.
//
// Depends only on ArduinoJson (not on the web server), so it can be unit
// tested on the host. Numbers are rounded to 2 decimals here: rounding is a
// presentation concern.
namespace airmonitor::server::json {

namespace dto = domain::services;

void write(const dto::CurrentDto& in, JsonDocument& out);
void write(const dto::StatisticsDto& in, JsonDocument& out);
void write(const dto::StatusDto& in, JsonDocument& out);
void write(const dto::ConfigDto& in, JsonDocument& out);
void write(const dto::RemotePostResultDto& in, JsonDocument& out);
void write(const dto::PromotionResultDto& in, JsonDocument& out);

// Items of a list response (sensors, remote devices).
void write(const dto::SensorDto& in, JsonObject out);
void write(const dto::RemoteDeviceDto& in, JsonObject out);
void write(const dto::PromotionDto& in, JsonObject out);

// History streaming: the opening part ({"hours":..,"samples":[) and one
// sample. Return the bytes written (0 if `size` is too small).
size_t writeHistoryHeader(const dto::HistoryInfoDto& in, char* buf, size_t size);
size_t writeHistorySample(const dto::HistorySampleDto& in, char* buf, size_t size);
constexpr const char* kHistoryFooter = "]}";

// {"error": message}
void writeError(const char* message, JsonDocument& out);

// Parse the POST /api/v1/remote body into `out`. Only the JSON shape is
// checked here (syntax, types); the content rules belong to the business
// layer. The strings in `out` point into `doc`, which must outlive `out`.
// Returns false (and sets `error`) when the body is not a JSON object.
bool readRemotePost(const char* body, size_t length, JsonDocument& doc, dto::RemotePostRequestDto& out,
                    const char*& error);

// Parse the POST /api/v1/remote/promotions body ({"metric":..,"device":..}).
// Same contract as readRemotePost.
bool readPromotion(const char* body, size_t length, JsonDocument& doc, dto::PromotionRequestDto& out,
                   const char*& error);

} // namespace airmonitor::server::json
