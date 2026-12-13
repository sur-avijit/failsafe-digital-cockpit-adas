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

import 'dart:async';

import '../models/adas_data.dart';
import 'adas_transport.dart';

/// Synthetic v1.2 telemetry for dashboard development and UI validation.
/// This is display/test data only; it does not represent physical sensors.
class AdasSimulatorTransport implements AdasTransport {
  final StreamController<AdasData> _controller =
      StreamController<AdasData>.broadcast();

  Timer? _timer;
  int _sequence = 0;

  @override
  AdasTransportKind get kind => AdasTransportKind.simulator;

  @override
  Stream<AdasData> get dataStream => _controller.stream;

  @override
  Future<void> start() async {
    if (_timer != null) return;

    _publish();
    _timer = Timer.periodic(
      const Duration(milliseconds: 500),
      (_) => _publish(),
    );
  }

  void _publish() {
    _sequence++;
    final phase = (_sequence - 1) % 40;

    var severity = AdasSeverity.clear;
    var hcStatus = SensorStatus.valid;
    var vlStatus = SensorStatus.unavailable;
    var qnxStatus = QnxNodeStatus.online;
    bool? linkConnected = true;
    var motionEvent = MotionEvent.none;
    var latestEvent = 'System operating normally';

    double hcDistance = 92.0 + ((_sequence % 8) * 2.1);
    double jerk = 0.35;

    // Cycle through representative dashboard states.
    if (phase >= 10 && phase <= 19) {
      severity = AdasSeverity.caution;
      hcDistance = 38.0 - ((phase - 10) * 0.7);
      latestEvent = 'Obstacle entering caution range';
    } else if (phase >= 20 && phase <= 24) {
      severity = AdasSeverity.critical;
      hcDistance = 18.0 + ((phase - 20) * 1.2);
      latestEvent = 'Obstacle inside critical range';
    } else if (phase >= 25 && phase <= 29) {
      severity = AdasSeverity.caution;
      hcStatus = SensorStatus.timeout;
      hcDistance = 0;
      latestEvent = 'HC-SR04 echo timeout';
    } else if (phase >= 30 && phase <= 34) {
      qnxStatus = QnxNodeStatus.offline;
      linkConnected = false;
      latestEvent = 'QNX telemetry link unavailable';
    } else if (phase >= 35) {
      severity = AdasSeverity.caution;
      motionEvent = MotionEvent.jerk;
      jerk = 5.8 + ((phase - 35) * 0.3);
      latestEvent = 'Motion event: elevated jerk detected';
    }

    final green =
        severity == AdasSeverity.clear && hcStatus == SensorStatus.valid;
    final yellow = severity == AdasSeverity.caution;
    final red = severity == AdasSeverity.critical;

    _controller.add(
      AdasData(
        version: 2,
        sequence: _sequence,
        timestamp: DateTime.now().toUtc(),
        // Legacy fields are populated only to keep the common model coherent
        // while the old TCP wire format is being migrated.
        systemStatus: qnxStatus == QnxNodeStatus.offline
            ? AdasSystemStatus.unavailable
            : AdasSystemStatus.active,
        fcw: severity == AdasSeverity.critical
            ? AdasWarningStatus.warning
            : AdasWarningStatus.clear,
        ldw: AdasWarningStatus.clear,
        pedestrian: PedestrianStatus.notDetected,
        blindSpotLeft: AdasWarningStatus.clear,
        blindSpotRight: AdasWarningStatus.clear,
        objectCount: severity == AdasSeverity.clear ? 0 : 1,
        severity: severity,
        hcSr04DistanceCm: hcStatus == SensorStatus.valid ? hcDistance : null,
        hcSr04Status: hcStatus,
        vl53l1xDistanceCm: null,
        vl53l1xStatus: vlStatus,
        hcSr04Source: SensorSource.simulated,
        vl53l1xSource: SensorSource.disabled,
        mpu6050Source: SensorSource.simulated,
        accelerationX: motionEvent == MotionEvent.jerk ? 1.8 : 0.04,
        accelerationY: motionEvent == MotionEvent.jerk ? 0.9 : -0.02,
        accelerationZ: motionEvent == MotionEvent.jerk ? 10.7 : 9.81,
        angularRateX: motionEvent == MotionEvent.jerk ? 24.0 : 0.4,
        angularRateY: motionEvent == MotionEvent.jerk ? 12.0 : -0.3,
        angularRateZ: motionEvent == MotionEvent.jerk ? 8.0 : 0.2,
        jerkMagnitude: jerk,
        motionEvent: motionEvent,
        greenLed: green ? LedState.on : LedState.off,
        yellowLed: yellow ? LedState.on : LedState.off,
        redLed: red ? LedState.on : LedState.off,
        qnxStatus: qnxStatus,
        qnxToAglConnected: linkConnected,
        latestEvent: latestEvent,
      ),
    );
  }

  @override
  Future<void> stop() async {
    _timer?.cancel();
    _timer = null;
  }

  @override
  Future<void> dispose() async {
    await stop();
    await _controller.close();
  }
}
