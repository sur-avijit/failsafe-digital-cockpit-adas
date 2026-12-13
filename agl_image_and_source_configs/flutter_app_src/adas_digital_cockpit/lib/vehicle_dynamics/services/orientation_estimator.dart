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

import 'dart:math' as math;

import '../../adas/models/adas_data.dart';
import '../models/vehicle_orientation.dart';

/// Fuses MPU6050 accelerometer and gyroscope telemetry already decoded by
/// AdasTcpTransport. No new sensor connection or TCP protocol is required.
///
/// Axis convention assumed by this initial implementation:
///   accelerationX / angularRateX -> roll axis
///   accelerationY / angularRateY -> pitch axis
///   angularRateZ                  -> yaw axis
///
/// The physical MPU6050 mounting orientation must be checked during bring-up.
/// If the board axes differ, change the mapping here (not in the painter).
class OrientationEstimator {
  OrientationEstimator({this.gyroWeight = 0.98});

  final double gyroWeight;
  static const double _radToDeg = 180.0 / math.pi;

  VehicleOrientation _orientation = VehicleOrientation.zero;
  DateTime? _lastTimestamp;
  bool _initialized = false;

  VehicleOrientation get orientation => _orientation;

  void markDataGap() {
    // Preserve the last displayed attitude, but do not integrate across a gap.
    _lastTimestamp = null;
  }

  VehicleOrientation? update(AdasData data) {
    final ax = data.accelerationX;
    final ay = data.accelerationY;
    final az = data.accelerationZ;
    final gx = data.angularRateX;
    final gy = data.angularRateY;
    final gz = data.angularRateZ;

    if (ax == null || ay == null || az == null ||
        gx == null || gy == null || gz == null) {
      markDataGap();
      return null;
    }

    final accelMagnitude = math.sqrt(ax * ax + ay * ay + az * az);
    if (!accelMagnitude.isFinite || accelMagnitude < 0.5) {
      markDataGap();
      return null;
    }

    // Tilt estimates from gravity. These are most reliable when linear
    // acceleration is small; gyroscope integration carries short-term motion.
    final accelRoll = math.atan2(ay, az) * _radToDeg;
    final accelPitch = math.atan2(-ax, math.sqrt(ay * ay + az * az)) * _radToDeg;

    final previousTime = _lastTimestamp;
    final currentTime = data.timestamp;
    _lastTimestamp = currentTime;

    if (!_initialized || previousTime == null) {
      _orientation = VehicleOrientation(
        roll: accelRoll,
        pitch: accelPitch,
        yaw: _orientation.yaw,
      );
      _initialized = true;
      return _orientation;
    }

    final rawDt = currentTime.difference(previousTime).inMicroseconds / 1e6;
    // Ignore duplicate/out-of-order samples and cap long gaps to avoid jumps.
    if (!rawDt.isFinite || rawDt <= 0) return _orientation;
    final dt = rawDt.clamp(0.001, 0.10).toDouble();

    final roll = gyroWeight * (_orientation.roll + gx * dt) +
        (1.0 - gyroWeight) * accelRoll;
    final pitch = gyroWeight * (_orientation.pitch + gy * dt) +
        (1.0 - gyroWeight) * accelPitch;
    final yaw = _wrapDegrees(_orientation.yaw + gz * dt);

    _orientation = VehicleOrientation(
      roll: roll,
      pitch: pitch,
      yaw: yaw,
    );
    return _orientation;
  }

  double _wrapDegrees(double value) {
    var wrapped = value % 360.0;
    if (wrapped > 180.0) wrapped -= 360.0;
    if (wrapped < -180.0) wrapped += 360.0;
    return wrapped;
  }
}
