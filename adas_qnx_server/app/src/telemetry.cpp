/*
 * Copyright 2026 Avijit Sur
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0.
 * You may not use this file except in compliance with the License.
 * You may obtain a copy of the License at:
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 */

#include "adas_server.hpp"

namespace adas {

uint64_t monotonicMs() {
  struct timespec ts{};
  if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
  return static_cast<uint64_t>(ts.tv_sec) * 1000ULL +
         static_cast<uint64_t>(ts.tv_nsec / 1000000ULL);
}

const char* severityText(uint8_t value) {
  switch (value) {
    case 0: return "clear";
    case 1: return "caution";
    case 2: return "critical";
    default: return "unavailable";
  }
}

const char* sensorStatusText(uint8_t value) {
  switch (value) 
  {
    case 0: return "valid";
    case 1: return "fault";
    case 2: return "timeout";
    default: return "unavailable";
  }
}

const char* motionEventText(uint8_t value) 
{
  switch (value) 
  {
    case 0: return "none";
    case 1: return "jerk";
    case 2: return "impact";
    case 3: return "tilt";
    default: return "unavailable";
  }
}

const char* ledStateText(uint8_t value) {
  switch (value) 
  {
    case 0: return "off";
    case 1: return "on";
    default: return "unknown";
  }
}

const char* qnxStatusText(uint8_t value) {
  switch (value) {
    case 0: return "online";
    case 1: return "offline";
    default: return "unknown";
  }
}

bool appendSensorValue(char* out, size_t outSize, size_t* offset,
                       const char* key, double value, uint8_t status) 
{
  const int n = status == 0
      ? std::snprintf(out + *offset, outSize - *offset,
                      ",\"%s\":%.2f", key, value)
      : std::snprintf(out + *offset, outSize - *offset,
                      ",\"%s\":null", key);
  if (n <= 0 || static_cast<size_t>(n) >= outSize - *offset) return false;
  *offset += static_cast<size_t>(n);
  return true;
}

/* 
* Called only by the lower-priority TCP publisher, not by the sensor thread.
* Wire schema v3 identifies real and simulated data sources; v4.0 adds optional VL53L1X/fusion fields.
* Invalid/unavailable sensor readings are emitted as JSON null, with their
* corresponding status field carrying the reason.
*/
bool serializeSnapshot(const AdasSnapshot& snapshot, 
                       char* out, 
                       size_t outSize,
                       size_t* writtenBytes) {
                       
  struct timespec ts{};
  if (clock_gettime(CLOCK_REALTIME, &ts) != 0) { 
     return false; 
  }

  struct tm utc{};
  if (gmtime_r(&ts.tv_sec, &utc) == nullptr) {
     return false;
  }

  char timestamp[40]{};
  const size_t timestampLen = strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", &utc);
  if (timestampLen == 0) return false;

  int n = std::snprintf(
      out, outSize,
      "{\"version\":3,\"sequence\":%llu,\"timestamp\":\"%s.%03ldZ\","
      "\"severity\":\"%s\","
      "\"hcSr04Status\":\"%s\","
      "\"vl53l1xStatus\":\"%s\",\"hcSr04Source\":\"real\",\"vl53l1xSource\":\"real\",\"mpu6050Source\":\"real\","
      "\"vl53l1xRangeStatus\":%u,\"vl53l1xSignalMcps\":%.3f,\"vl53l1xAmbientMcps\":%.3f,"
      "\"distanceFusionStatus\":%u,"
      "\"accelerationX\":%.3f,\"accelerationY\":%.3f,"
      "\"accelerationZ\":%.3f,"
      "\"angularRateX\":%.3f,\"angularRateY\":%.3f,"
      "\"angularRateZ\":%.3f,\"jerkMagnitude\":%.3f,"
      "\"mpuCompatibleStatus\":\"%s\",\"mpuWhoAmI\":%u,"
      "\"motionEvent\":\"%s\","
      "\"greenLed\":\"%s\",\"blueLed\":\"%s\","
      "\"redLed\":\"%s\",\"qnxStatus\":\"%s\","
      "\"qnxToAglConnected\":%s,\"latestEvent\":\"",
      static_cast<unsigned long long>(snapshot.sequence), timestamp,
      ts.tv_nsec / 1000000L, severityText(snapshot.severity),
      sensorStatusText(snapshot.hcSr04Status),
      sensorStatusText(snapshot.vl53l1xStatus),
      static_cast<unsigned>(snapshot.vl53l1xRangeStatus),
      snapshot.vl53l1xSignalMcps, snapshot.vl53l1xAmbientMcps,
      static_cast<unsigned>(snapshot.distanceFusionStatus),
      snapshot.accelerationX, snapshot.accelerationY, snapshot.accelerationZ,
      snapshot.angularRateX, snapshot.angularRateY, snapshot.angularRateZ,
      snapshot.jerkMagnitude, sensorStatusText(snapshot.mpuCompatibleStatus),
      static_cast<unsigned>(snapshot.mpuWhoAmI),
      motionEventText(snapshot.motionEvent),
      ledStateText(snapshot.greenLed), ledStateText(snapshot.blueLed),
      ledStateText(snapshot.redLed), qnxStatusText(snapshot.qnxStatus),
      g_clientConnected.load() ? "true" : "false");

  if (n <= 0 || static_cast<size_t>(n) >= outSize) { return false; }
  size_t offset = static_cast<size_t>(n);

  //Escape quotes/backslashes so event text cannot corrupt NDJSON.
  for (const char* p = snapshot.latestEvent; *p != '\0'; ++p) {
  
    if (*p == '"' || *p == '\\') {
      if (offset + 2 >= outSize) return false;
      out[offset++] = '\\';
      out[offset++] = *p;
    } 
    else if (static_cast<unsigned char>(*p) < 0x20) {
      if (offset + 1 >= outSize) return false;
      out[offset++] = ' ';
    } 
    else {
      if (offset + 1 >= outSize) { return false; }
      out[offset++] = *p;
    }
  }

  if (offset + 2 >= outSize) { return false; }
  out[offset++] = '"';

  if (!appendSensorValue(out, outSize, &offset, "hcSr04DistanceCm",
                         snapshot.hcSr04DistanceCm, snapshot.hcSr04Status) ||
      !appendSensorValue(out, outSize, &offset, "vl53l1xDistanceCm",
                         snapshot.vl53l1xDistanceCm, snapshot.vl53l1xStatus) ||
      !appendSensorValue(out, outSize, &offset, "fusedDistanceCm",
                         snapshot.fusedDistanceCm,
                         snapshot.distanceFusionStatus == 3 ? 3 : 0)) {
    return false;
  }

  if (offset + 2 >= outSize) return false;
  out[offset++] = '}';
  out[offset++] = '\n';
  out[offset] = '\0';
  *writtenBytes = offset;
  
  return true;
}


} // namespace adas
