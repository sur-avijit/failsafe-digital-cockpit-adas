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

uint8_t classifyDistance(double cm) {
  if (cm <= CRITICAL_DISTANCE_CM) return 2;
  if (cm <= WARNING_DISTANCE_CM) return 1;
  return 0;
}

uint8_t applySeverityHysteresis(uint8_t rawSeverity,
                                uint8_t& currentSeverity,
                                uint8_t& candidateSeverity,
                                unsigned& candidateCount) {
  if (rawSeverity == 3) {
    currentSeverity = 3; candidateSeverity = 3; candidateCount = 0;
    return currentSeverity;
  }
  if (currentSeverity == 3 || rawSeverity <= currentSeverity) {
    currentSeverity = rawSeverity; // worsening risk is immediate
    candidateSeverity = rawSeverity; candidateCount = 0;
    return currentSeverity;
  }
  if (candidateSeverity != rawSeverity) {
    candidateSeverity = rawSeverity; candidateCount = 1;
  } else if (candidateCount < 2) {
    ++candidateCount;
  }
  if (candidateCount >= 2) {
    currentSeverity = rawSeverity; // recovery requires two valid samples
    candidateCount = 0;
  }
  return currentSeverity;
}

AdasSnapshot acquireSnapshot(uint64_t sequence,
                             uint8_t& currentSeverity,
                             uint8_t& candidateSeverity,
                             unsigned& candidateCount) {
  AdasSnapshot s{};
  s.sequence = sequence; 
  s.qnxStatus = 0;
  const HcMeasurement hc = measureHcSr04();
  const uint64_t nowMs = monotonicMs();
  s.hcSr04Status = hcStatusCode(hc.status);
  s.hcSr04DistanceCm = hc.status == HcMeasureStatus::OK ? hc.distanceCm : 0.0;

  const Vl53Reading vl = getVl53Reading(nowMs);
  s.vl53l1xStatus = vl.status;
  s.vl53l1xRangeStatus = vl.rangeStatus;
  s.vl53l1xDistanceCm = vl.status == 0 ? vl.distanceCm : 0.0;
  s.vl53l1xSignalMcps = vl.signalMcps;
  s.vl53l1xAmbientMcps = vl.ambientMcps;

  const bool hcValid = s.hcSr04Status == 0;
  const bool vlValid = s.vl53l1xStatus == 0;
  double fusedDistance = 0.0;
  uint8_t fusionStatus = 3;
  
  if (hcValid && vlValid) {
    fusedDistance = std::min(s.hcSr04DistanceCm, s.vl53l1xDistanceCm);
    fusionStatus = 0;
  } 
  else if (hcValid) {
    fusedDistance = s.hcSr04DistanceCm; fusionStatus = 1;
  } 
  else if (vlValid) {
    fusedDistance = s.vl53l1xDistanceCm; fusionStatus = 2;
  }
  s.distanceFusionStatus = fusionStatus;
  s.fusedDistanceCm = fusedDistance;
  
  const uint8_t rawSeverity = fusionStatus == 3 ? 3 : classifyDistance(fusedDistance);
  
  s.severity = applySeverityHysteresis(
      rawSeverity, currentSeverity, candidateSeverity, candidateCount);

  if (s.severity == 3) {
    setLeds(false, false, false);
    s.greenLed = s.blueLed = s.redLed = 0;
    std::snprintf(s.latestEvent, sizeof(s.latestEvent),
                  "Both distance sensors unavailable");
  } 
  else if (s.severity == 2) {
    setLeds(false, false, true);
    s.greenLed = 0; s.blueLed = 0; s.redLed = 1;
    std::snprintf(s.latestEvent, sizeof(s.latestEvent),
                  "Obstacle distance %.1f cm: CRITICAL", fusedDistance);
  } 
  else if (s.severity == 1) {
    setLeds(false, true, false);
    s.greenLed = 0; s.blueLed = 1; s.redLed = 0;
    std::snprintf(s.latestEvent, sizeof(s.latestEvent),
                  "Obstacle distance %.1f cm: CAUTION", fusedDistance);
  } 
  else {
    setLeds(true, false, false);
    s.greenLed = 1; s.blueLed = 0; s.redLed = 0;
    std::snprintf(s.latestEvent, sizeof(s.latestEvent),
                  "Obstacle distance %.1f cm: CLEAR", fusedDistance);
  }
  const MpuReading imu = getMpuReading(nowMs);
  s.mpuCompatibleStatus = imu.status;
  s.mpuWhoAmI = imu.whoAmI;
  s.accelerationX = imu.ax; s.accelerationY = imu.ay; s.accelerationZ = imu.az;
  s.angularRateX = imu.gx; s.angularRateY = imu.gy; s.angularRateZ = imu.gz;
  s.temperatureC = imu.temperatureC;
  s.jerkMagnitude = imu.status == 0 ? imu.jerk : 0.0;
  s.motionEvent = (imu.status == 0 && imu.jerk >= JERK_EVENT_THRESHOLD) ? 1 :
                  (imu.status == 0 ? 0 : 4);
  if (s.motionEvent == 1)
    std::snprintf(s.latestEvent, sizeof(s.latestEvent),
                  "Real IMU high-jerk event");
  return s;
}

void publishLatestSnapshot(const AdasSnapshot& snapshot) {
  {
    std::lock_guard<std::mutex> lock(g_snapshotMutex);
    g_latestSnapshot = snapshot;
    ++g_snapshotGeneration;
    g_haveSnapshot = true;
  }
  g_snapshotChanged.notify_one();
}


void* sensorProducerThread(void*) {

  struct sigevent event{};
  SIGEV_PULSE_INIT(&event, g_sensorCoid, SIGEV_PULSE_PRIO_INHERIT,
                   PULSE_CODE_SENSOR_TIMER, 0);

  timer_t timerId{};
  if (timer_create(CLOCK_MONOTONIC, &event, &timerId) == -1) {
    std::perror("[SENSOR] timer_create");
    return nullptr;
  }

  struct itimerspec timerSpec{};
  timerSpec.it_value.tv_sec = SENSOR_PERIOD_MS / 1000;
  timerSpec.it_value.tv_nsec = (SENSOR_PERIOD_MS % 1000) * 1000000L;
  timerSpec.it_interval = timerSpec.it_value;
  if (timer_settime(timerId, 0, &timerSpec, nullptr) == -1) {
    std::perror("[SENSOR] timer_settime");
    timer_delete(timerId);
    return nullptr;
  }

  uint64_t sequence = 0;
  uint8_t currentSeverity = 3;
  uint8_t candidateSeverity = 3;
  unsigned candidateCount = 0;
  ReceiveBuffer receiveBuffer{};
  AdasIpcMessage message{};
  message.type = MSG_TYPE_ADAS_DATA;
  message.payloadLen = static_cast<uint16_t>(sizeof(AdasSnapshot));

  while (g_running.load()) {
    const int rcvid = MsgReceivePulse(g_sensorChid, &receiveBuffer.pulse,
                                      sizeof(receiveBuffer.pulse), nullptr);
    if (rcvid == -1) {
      if (errno == EINTR) continue;
      std::perror("[SENSOR] MsgReceivePulse");
      break;
    }
    if (rcvid != 0) continue;

    if (receiveBuffer.pulse.code == PULSE_CODE_STOP) break;
    if (receiveBuffer.pulse.code != PULSE_CODE_SENSOR_TIMER) continue;

    // Acquire hardware data and update the physical LEDs here. JSON formatting
    // and TCP remain outside this producer thread.
    message.snapshot = acquireSnapshot(++sequence, currentSeverity,
                                        candidateSeverity, candidateCount);
    const size_t messageBytes = offsetof(AdasIpcMessage, snapshot) +
                                sizeof(message.snapshot);
    if (MsgSend(g_ipcCoid, &message, messageBytes, nullptr, 0) == -1) {
      if (g_running.load()) std::perror("[SENSOR] MsgSend");
    }
  }

  timer_delete(timerId);
  return nullptr;
}


// This receiver is intentionally short. It copies the fixed-size snapshot and
// replies immediately, so the producer is not held up by TCP transmission.
void* ipcReceiverThread(void*) {

  ReceiveBuffer receiveBuffer{};

  while (g_running.load()) {
  
    const int rcvid = MsgReceive(g_ipcChid, 
                                 &receiveBuffer,
                                 sizeof(receiveBuffer), 
                                 nullptr);
    if (rcvid == -1) {
      if (errno == EINTR) { continue; }
      std::perror("[IPC] MsgReceive");
      break;
    }

    if (rcvid == 0) {
      if (receiveBuffer.pulse.code == PULSE_CODE_STOP) break;
      continue;
    }

    if (receiveBuffer.msg.type != MSG_TYPE_ADAS_DATA ||
        receiveBuffer.msg.payloadLen != sizeof(AdasSnapshot)) {
      MsgError(rcvid, EINVAL);
      continue;
    }

    publishLatestSnapshot(receiveBuffer.msg.snapshot);
    if (MsgReply(rcvid, EOK, nullptr, 0) == -1 && g_running.load()) {
      std::perror("[IPC] MsgReply");
    }
  }
  return nullptr;
}


} // namespace adas
