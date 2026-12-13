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

enum AdasSystemStatus {
  active,
  degraded,
  inactive,
  unavailable,
}

enum AdasWarningStatus {
  clear,
  warning,
  unavailable,
}

enum PedestrianStatus {
  notDetected,
  detected,
  unavailable,
}

enum AdasSeverity {
  clear,
  caution,
  critical,
  unavailable,
}

enum SensorStatus {
  valid,
  fault,
  timeout,
  unavailable,
}

/// Origin of a sensor value reported by the QNX ADAS node.
enum SensorSource {
  real,
  simulated,
  disabled,
  unavailable,
}

enum LedState {
  on,
  off,
  unknown,
}

enum QnxNodeStatus {
  online,
  offline,
  unknown,
}

enum MotionEvent {
  none,
  jerk,
  impact,
  tilt,
  unavailable,
}

/// Common application-level telemetry model used by simulator and TCP transports.

class AdasData {
  final int version;
  final int sequence;
  final DateTime timestamp;

  final AdasSystemStatus systemStatus;
  final AdasWarningStatus fcw;
  final AdasWarningStatus ldw;
  final PedestrianStatus pedestrian;
  final AdasWarningStatus blindSpotLeft;
  final AdasWarningStatus blindSpotRight;
  final int objectCount;

  final AdasSeverity severity;

  final double? hcSr04DistanceCm;
  final SensorStatus hcSr04Status;
  final SensorSource hcSr04Source;
  final double? vl53l1xDistanceCm;
  final SensorStatus vl53l1xStatus;
  final SensorSource vl53l1xSource;
  final SensorSource mpu6050Source;

  final double? accelerationX;
  final double? accelerationY;
  final double? accelerationZ;
  final double? angularRateX;
  final double? angularRateY;
  final double? angularRateZ;
  final double? jerkMagnitude;
  final MotionEvent motionEvent;

  final LedState greenLed;
  final LedState blueLed;
  final LedState yellowLed;
  final LedState redLed;

  final QnxNodeStatus qnxStatus;
  final bool? qnxToAglConnected;
  final String? latestEvent;

  const AdasData({
    required this.version,
    required this.sequence,
    required this.timestamp,
    required this.systemStatus,
    required this.fcw,
    required this.ldw,
    required this.pedestrian,
    required this.blindSpotLeft,
    required this.blindSpotRight,
    required this.objectCount,
    this.severity = AdasSeverity.unavailable,
    this.hcSr04DistanceCm,
    this.hcSr04Status = SensorStatus.unavailable,
    this.hcSr04Source = SensorSource.unavailable,
    this.vl53l1xDistanceCm,
    this.vl53l1xStatus = SensorStatus.unavailable,
    this.vl53l1xSource = SensorSource.unavailable,
    this.mpu6050Source = SensorSource.unavailable,
    this.accelerationX,
    this.accelerationY,
    this.accelerationZ,
    this.angularRateX,
    this.angularRateY,
    this.angularRateZ,
    this.jerkMagnitude,
    this.motionEvent = MotionEvent.unavailable,
    this.greenLed = LedState.unknown,
    this.blueLed = LedState.unknown,
    this.yellowLed = LedState.unknown,
    this.redLed = LedState.unknown,
    this.qnxStatus = QnxNodeStatus.unknown,
    this.qnxToAglConnected,
    this.latestEvent,
  });
}
