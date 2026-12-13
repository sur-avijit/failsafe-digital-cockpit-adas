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


/// Vehicle attitude estimated from the existing MPU6050 telemetry.
/// Angles are expressed in degrees. Yaw is relative and will drift over time
/// because the MPU6050 has no magnetometer or absolute heading reference.
class VehicleOrientation {
  final double roll;
  final double pitch;
  final double yaw;

  const VehicleOrientation({
    required this.roll,
    required this.pitch,
    required this.yaw,
  });

  static const zero = VehicleOrientation(roll: 0, pitch: 0, yaw: 0);
}
