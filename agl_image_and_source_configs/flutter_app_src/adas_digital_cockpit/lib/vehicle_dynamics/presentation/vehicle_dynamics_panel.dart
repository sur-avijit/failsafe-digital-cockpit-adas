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
import 'package:flutter/material.dart';

import '../../adas/models/adas_data.dart';
import '../models/vehicle_orientation.dart';
import '../services/orientation_estimator.dart';

const _vehiclePanel = Color(0xFF111E2B);
const _vehicleBorder = Color(0xFF26384A);
const _vehicleText = Color(0xFFF3F7FA);
const _vehicleMuted = Color(0xFF9EADBA);
const _vehicleCyan = Color(0xFF42C8F5);
const _vehicleGreen = Color(0xFF42D392);

/// Self-contained vehicle dynamics panel. It consumes AdasData from the
/// existing Riverpod/TCP pipeline and renders a procedural 3D vehicle mesh
/// using Flutter CustomPainter (no additional package or asset required).
class VehicleDynamicsPanel extends StatefulWidget {
  final AdasData? data;
  final bool telemetryAvailable;

  const VehicleDynamicsPanel({
    super.key,
    required this.data,
    required this.telemetryAvailable,
  });

  @override
  State<VehicleDynamicsPanel> createState() => _VehicleDynamicsPanelState();
}

class _VehicleDynamicsPanelState extends State<VehicleDynamicsPanel> {
  final OrientationEstimator _estimator = OrientationEstimator();
  VehicleOrientation _orientation = VehicleOrientation.zero;
  bool _imuAvailable = false;

  @override
  void initState() {
    super.initState();
    _consume(widget.data, widget.telemetryAvailable);
  }

  @override
  void didUpdateWidget(covariant VehicleDynamicsPanel oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.data?.sequence != widget.data?.sequence ||
        oldWidget.telemetryAvailable != widget.telemetryAvailable) {
      _consume(widget.data, widget.telemetryAvailable);
    }
  }

  void _consume(AdasData? data, bool telemetryAvailable) {
    final sourceValid = data != null &&
        (data.mpu6050Source == SensorSource.real ||
            data.mpu6050Source == SensorSource.simulated);

    if (!telemetryAvailable || !sourceValid) {
      _imuAvailable = false;
      _estimator.markDataGap();
      return;
    }

    final estimate = _estimator.update(data);
    _imuAvailable = estimate != null;
    if (estimate != null) _orientation = estimate;
  }

  @override
  Widget build(BuildContext context) {
    final sourceLabel = !widget.telemetryAvailable || widget.data == null
        ? 'TELEMETRY WAITING'
        : switch (widget.data!.mpu6050Source) {
            SensorSource.real => 'MPU6050 REAL',
            SensorSource.simulated => 'MPU6050 SIMULATED',
            SensorSource.disabled => 'MPU6050 DISABLED',
            SensorSource.unavailable => 'MPU6050 UNAVAILABLE',
          };
    final statusColor = _imuAvailable ? _vehicleGreen : _vehicleMuted;

    return Container(
      width: double.infinity,
      padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 9),
      decoration: BoxDecoration(
        color: _vehiclePanel,
        borderRadius: BorderRadius.circular(11),
        border: Border.all(color: _vehicleBorder),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              const Icon(Icons.directions_car_filled,
                  color: _vehicleCyan, size: 16),
              const SizedBox(width: 6),
              const Expanded(
                child: Text(
                  'VEHICLE DYNAMICS',
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(
                    color: _vehicleText,
                    fontSize: 10,
                    fontWeight: FontWeight.w800,
                    letterSpacing: 0.8,
                  ),
                ),
              ),
              Container(
                width: 6,
                height: 6,
                decoration: BoxDecoration(
                  color: statusColor,
                  shape: BoxShape.circle,
                ),
              ),
              const SizedBox(width: 5),
              Text(sourceLabel,
                  style: TextStyle(
                    color: statusColor,
                    fontSize: 8,
                    fontWeight: FontWeight.w700,
                  )),
            ],
          ),
          const SizedBox(height: 4),
          Expanded(
            child: CustomPaint(
              painter: _Vehicle3dPainter(_orientation),
              child: const SizedBox.expand(),
            ),
          ),
          const SizedBox(height: 3),
          Row(
            children: [
              _AngleValue(label: 'ROLL', value: _orientation.roll),
              const Spacer(),
              _AngleValue(label: 'PITCH', value: _orientation.pitch),
              const Spacer(),
              _AngleValue(label: 'YAW*', value: _orientation.yaw),
            ],
          ),
          const SizedBox(height: 3),
          Text(
            _imuAvailable
                ? '* Relative yaw; gyro integration may drift'
                : 'Waiting for valid MPU6050 acceleration / gyro data',
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            style: const TextStyle(color: _vehicleMuted, fontSize: 8),
          ),
        ],
      ),
    );
  }
}

class _AngleValue extends StatelessWidget {
  final String label;
  final double value;

  const _AngleValue({required this.label, required this.value});

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        Text('$label ',
            style: const TextStyle(
                color: _vehicleMuted,
                fontSize: 8,
                fontWeight: FontWeight.w700)),
        Text('${value.toStringAsFixed(1)}°',
            style: const TextStyle(
                color: _vehicleText,
                fontSize: 10,
                fontWeight: FontWeight.w800,
                fontFeatures: [])),
      ],
    );
  }
}

/// Lightweight 3D mesh renderer. The car is assembled from shaded cuboids,
/// transformed in 3D (roll, pitch, yaw), then projected isometrically.
/// This is a real 3D-coordinate projection, not a flat rotating icon.
class _Vehicle3dPainter extends CustomPainter {
  final VehicleOrientation orientation;

  const _Vehicle3dPainter(this.orientation);

  @override
  void paint(Canvas canvas, Size size) {
    if (size.isEmpty) return;

    final center = Offset(size.width * 0.50, size.height * 0.53);
    // Keep the vehicle visually compact inside its equal-width dashboard card.
    // The panel itself remains the same width as the other two bottom panels.
    final scale = math.min(size.width / 5.8, size.height / 3.2) * 0.78;
    final roll = orientation.roll * math.pi / 180.0;
    final pitch = orientation.pitch * math.pi / 180.0;
    final yaw = orientation.yaw * math.pi / 180.0;

    // Subtle floor shadow gives the vehicle visual separation from the panel.
    final shadowPaint = Paint()..color = const Color(0x553A9DBB);
    canvas.drawOval(
      Rect.fromCenter(
        center: Offset(center.dx, center.dy + scale * 0.43),
        width: scale * 3.35,
        height: scale * 0.48,
      ),
      shadowPaint,
    );

    final parts = <_Cuboid>[
      // Four dark tyres, placed at the corners of the chassis.
      _Cuboid(-0.95, -0.67, 0.05, 0.55, 0.25, 0.48, const Color(0xFF101820)),
      _Cuboid(-0.95, 0.42, 0.05, 0.55, 0.25, 0.48, const Color(0xFF101820)),
      _Cuboid(0.92, -0.67, 0.05, 0.55, 0.25, 0.48, const Color(0xFF101820)),
      _Cuboid(0.92, 0.42, 0.05, 0.55, 0.25, 0.48, const Color(0xFF101820)),
      // Lower chassis and sculpted upper body.
      _Cuboid(0.0, -0.05, 0.34, 2.55, 1.38, 0.42, const Color(0xFF1686B4)),
      _Cuboid(0.02, -0.02, 0.62, 1.78, 1.17, 0.43, const Color(0xFF42C8F5)),
      // Cabin / glasshouse.
      _Cuboid(-0.08, -0.015, 1.02, 1.25, 0.91, 0.56, const Color(0xFF17445B)),
      // Front and rear glass accents.
      _Cuboid(0.58, -0.015, 1.04, 0.30, 0.86, 0.035, const Color(0xFF8BDCF4)),
      _Cuboid(-0.72, -0.015, 1.04, 0.25, 0.86, 0.035, const Color(0xFF8BDCF4)),
    ];

    final faces = <_PaintFace>[];
    for (final part in parts) {
      faces.addAll(part.faces(roll: roll, pitch: pitch, yaw: yaw));
    }
    faces.sort((a, b) => a.depth.compareTo(b.depth));

    for (final face in faces) {
      final path = Path();
      final first = _project(face.points.first, center, scale);
      path.moveTo(first.dx, first.dy);
      for (final point in face.points.skip(1)) {
        final p = _project(point, center, scale);
        path.lineTo(p.dx, p.dy);
      }
      path.close();
      canvas.drawPath(path, Paint()..color = face.color);
      canvas.drawPath(
        path,
        Paint()
          ..style = PaintingStyle.stroke
          ..strokeWidth = 0.7
          ..color = const Color(0x5539D0F5),
      );
    }

    // Small orientation axes provide a visual reference without adding UI noise.
    final axisPaint = Paint()
      ..color = const Color(0x6642C8F5)
      ..strokeWidth = 1.0;
    canvas.drawLine(
      Offset(center.dx - scale * 1.8, center.dy + scale * 0.88),
      Offset(center.dx + scale * 1.8, center.dy + scale * 0.88),
      axisPaint,
    );
  }

  Offset _project(_Point3 p, Offset center, double scale) {
    // Isometric projection of the rotated 3D point.
    final x = (p.x - p.y) * 0.78;
    final y = (p.x + p.y) * 0.34 - p.z * 0.92;
    return Offset(center.dx + x * scale, center.dy + y * scale);
  }

  @override
  bool shouldRepaint(covariant _Vehicle3dPainter oldDelegate) =>
      oldDelegate.orientation.roll != orientation.roll ||
      oldDelegate.orientation.pitch != orientation.pitch ||
      oldDelegate.orientation.yaw != orientation.yaw;
}

class _Point3 {
  final double x;
  final double y;
  final double z;

  const _Point3(this.x, this.y, this.z);

  _Point3 rotate({required double roll, required double pitch, required double yaw}) {
    // Euler rotation order: roll (X), pitch (Y), yaw (Z).
    final cr = math.cos(roll), sr = math.sin(roll);
    final cp = math.cos(pitch), sp = math.sin(pitch);
    final cy = math.cos(yaw), sy = math.sin(yaw);

    final x1 = x;
    final y1 = y * cr - z * sr;
    final z1 = y * sr + z * cr;

    final x2 = x1 * cp + z1 * sp;
    final y2 = y1;
    final z2 = -x1 * sp + z1 * cp;

    return _Point3(x2 * cy - y2 * sy, x2 * sy + y2 * cy, z2);
  }
}

class _PaintFace {
  final List<_Point3> points;
  final Color color;
  final double depth;

  const _PaintFace(this.points, this.color, this.depth);
}

class _Cuboid {
  final double x;
  final double y;
  final double z;
  final double length;
  final double width;
  final double height;
  final Color color;

  const _Cuboid(this.x, this.y, this.z, this.length, this.width, this.height, this.color);

  List<_PaintFace> faces({required double roll, required double pitch, required double yaw}) {
    final x0 = x - length / 2, x1 = x + length / 2;
    final y0 = y - width / 2, y1 = y + width / 2;
    final z0 = z - height / 2, z1 = z + height / 2;
    final vertices = <_Point3>[
      _Point3(x0, y0, z0), _Point3(x1, y0, z0),
      _Point3(x1, y1, z0), _Point3(x0, y1, z0),
      _Point3(x0, y0, z1), _Point3(x1, y0, z1),
      _Point3(x1, y1, z1), _Point3(x0, y1, z1),
    ].map((p) => p.rotate(roll: roll, pitch: pitch, yaw: yaw)).toList();

    const indices = <List<int>>[
      [0, 1, 2, 3], [4, 7, 6, 5],
      [0, 4, 5, 1], [1, 5, 6, 2],
      [2, 6, 7, 3], [3, 7, 4, 0],
    ];
    const shade = <double>[0.58, 1.0, 0.78, 0.68, 0.52, 0.72];

    return List<_PaintFace>.generate(indices.length, (i) {
      final points = indices[i].map((index) => vertices[index]).toList();
      final depth = points.fold<double>(0, (sum, p) => sum + p.x + p.y + p.z) / 4;
      return _PaintFace(points, _shade(color, shade[i]), depth);
    });
  }
}

Color _shade(Color color, double factor) {
  return Color.fromARGB(
    color.alpha,
    (color.red * factor).round().clamp(0, 255).toInt(),
    (color.green * factor).round().clamp(0, 255).toInt(),
    (color.blue * factor).round().clamp(0, 255).toInt(),
  );
}
