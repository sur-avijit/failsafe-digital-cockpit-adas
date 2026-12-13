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

import 'dart:ui' show FontFeature;

import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../models/adas_data.dart';
import '../providers/adas_provider.dart';
import '../transport/adas_transport.dart';
import '../../vehicle_dynamics/presentation/vehicle_dynamics_panel.dart';

const _background = Color(0xFF08111B);
const _panel = Color(0xFF111E2B);
const _panelBorder = Color(0xFF26384A);
const _primaryText = Color(0xFFF3F7FA);
const _secondaryText = Color(0xFF9EADBA);
const _cyan = Color(0xFF42C8F5);
const _green = Color(0xFF42D392);
const _yellow = Color(0xFFFFC857);
const _red = Color(0xFFFF5F67);

class AdasDashboard extends ConsumerStatefulWidget {
  const AdasDashboard({super.key});

  @override
  ConsumerState<AdasDashboard> createState() => _AdasDashboardState();
}

class _AdasDashboardState extends ConsumerState<AdasDashboard> {
  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addPostFrameCallback((_) {
      ref.read(adasProvider.notifier).start();
    });
  }

  @override
  Widget build(BuildContext context) {
    final state = ref.watch(adasProvider);
    final data = state.data;
    final transportDataAvailable =
        state.connected && !state.stale && data != null;
    final qnxTelemetryAvailable = transportDataAvailable &&
        data!.qnxStatus == QnxNodeStatus.online &&
        data!.qnxToAglConnected != false;

    final severity =
        qnxTelemetryAvailable ? data!.severity : AdasSeverity.unavailable;
    final severityLabel = switch (severity) {
      AdasSeverity.clear => 'CLEAR',
      AdasSeverity.caution => 'CAUTION',
      AdasSeverity.critical => 'CRITICAL',
      AdasSeverity.unavailable => 'UNAVAILABLE',
    };
    final severityColor = switch (severity) {
      AdasSeverity.clear => _green,
      AdasSeverity.caution => _yellow,
      AdasSeverity.critical => _red,
      AdasSeverity.unavailable => _secondaryText,
    };

    final qnxLabel = !transportDataAvailable
        ? 'QNX STATUS UNKNOWN'
        : switch (data!.qnxStatus) {
            QnxNodeStatus.online => 'QNX ONLINE',
            QnxNodeStatus.offline => 'QNX OFFLINE',
            QnxNodeStatus.unknown => 'QNX STATUS UNKNOWN',
          };
    final transportLabel = switch (state.transportKind) {
      AdasTransportKind.simulator => 'SIMULATOR',
      AdasTransportKind.network => 'TCP',
      AdasTransportKind.sharedMemory => 'SHARED MEMORY',
    };

    return Scaffold(
      backgroundColor: _background,
      body: SafeArea(
        child: Padding(
          padding: const EdgeInsets.all(12),
          child: Column(
            children: [
              _buildHeader(qnxLabel, transportLabel),
              const SizedBox(height: 8),
              _buildSystemBanner(
                severityLabel: severityLabel,
                severityColor: severityColor,
                dataAvailable: qnxTelemetryAvailable,
                error: state.error,
              ),
              const SizedBox(height: 8),
              Expanded(
                child: Column(
                  children: [
                    Expanded(
                      flex: 11,
                      child: Row(
                        children: [
                          Expanded(
                            child: _buildAdasPanel(
                              severityLabel,
                              severityColor,
                              qnxTelemetryAvailable,
                              data,
                            ),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: _buildDistancePanel(
                                data, qnxTelemetryAvailable),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child:
                                _buildMotionPanel(data, qnxTelemetryAvailable),
                          ),
                        ],
                      ),
                    ),
                    const SizedBox(height: 8),
                    Expanded(
                      flex: 9,
                      child: Row(
                        children: [
                          Expanded(
                            child: _buildSafetyPanel(
                              data,
                              qnxTelemetryAvailable,
                              transportDataAvailable,
                            ),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: _buildLatestEventPanel(
                                data, transportDataAvailable),
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: VehicleDynamicsPanel(
                              data: data,
                              telemetryAvailable: qnxTelemetryAvailable,
                            ),
                          ),
                        ],
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 5),
              _buildFooter(data, transportDataAvailable, transportLabel),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildHeader(String qnxLabel, String transportLabel) {
    return SizedBox(
      height: 34,
      child: Row(
        children: [
          const Icon(Icons.directions_car_filled, color: _cyan, size: 25),
          const SizedBox(width: 8),
          const Expanded(
            child: Text(
              'DIGITAL COCKPIT',
              maxLines: 1,
              style: TextStyle(
                color: _primaryText,
                fontSize: 19,
                fontWeight: FontWeight.w800,
                letterSpacing: 1.5,
              ),
            ),
          ),
          const _HeaderTag(label: 'QNX SAFETY ISLAND', color: _cyan),
          const SizedBox(width: 8),
          _HeaderTag(
            label: qnxLabel,
            color: qnxLabel == 'QNX ONLINE' ? _green : _yellow,
          ),
          const SizedBox(width: 8),
          const _HeaderTag(label: 'TABLETOP TEST MODE', color: _secondaryText),
          const SizedBox(width: 8),
          _HeaderTag(label: transportLabel, color: _cyan),
        ],
      ),
    );
  }

  Widget _buildSystemBanner({
    required String severityLabel,
    required Color severityColor,
    required bool dataAvailable,
    required String? error,
  }) {
    return Container(
      height: 42,
      width: double.infinity,
      padding: const EdgeInsets.symmetric(horizontal: 14),
      decoration: BoxDecoration(
        color: const Color(0xFF142333),
        borderRadius: BorderRadius.circular(10),
        border: Border.all(color: severityColor.withOpacity(0.65)),
      ),
      child: Row(
        children: [
          Icon(
            dataAvailable ? Icons.shield_outlined : Icons.link_off,
            color: severityColor,
            size: 20,
          ),
          const SizedBox(width: 9),
          const Text(
            'ADAS STATUS',
            style: TextStyle(
              color: _secondaryText,
              fontSize: 11,
              fontWeight: FontWeight.w700,
              letterSpacing: 1,
            ),
          ),
          const SizedBox(width: 12),
          Text(
            dataAvailable ? severityLabel : 'TELEMETRY UNAVAILABLE / STALE',
            style: TextStyle(
              color: severityColor,
              fontSize: 15,
              fontWeight: FontWeight.w900,
              letterSpacing: 1.1,
            ),
          ),
          const Spacer(),
          if (error != null)
            Flexible(
              child: Text(
                error,
                maxLines: 1,
                overflow: TextOverflow.ellipsis,
                textAlign: TextAlign.right,
                style: const TextStyle(color: _yellow, fontSize: 10),
              ),
            ),
        ],
      ),
    );
  }

  Widget _buildAdasPanel(
    String severityLabel,
    Color severityColor,
    bool available,
    AdasData? data,
  ) {
    return _Panel(
      title: 'ADAS STATUS',
      icon: Icons.shield_outlined,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          Center(
            child: FittedBox(
              fit: BoxFit.scaleDown,
              child: Text(
                severityLabel,
                style: TextStyle(
                  color: severityColor,
                  fontSize: 31,
                  fontWeight: FontWeight.w900,
                  letterSpacing: 1.2,
                ),
              ),
            ),
          ),
          const SizedBox(height: 12),
          _KeyValueLine(
            label: 'QNX ADAS',
            value: !available
                ? 'UNKNOWN'
                : data!.systemStatus == AdasSystemStatus.active
                    ? 'ACTIVE'
                    : data!.systemStatus.name.toUpperCase(),
            valueColor: available ? _green : _secondaryText,
          ),
          const SizedBox(height: 7),
          _KeyValueLine(
            label: 'SENSOR INPUT',
            value: !available ? 'UNAVAILABLE' : _sensorSummary(data!),
            valueColor: available ? _cyan : _secondaryText,
          ),
        ],
      ),
    );
  }

  Widget _buildDistancePanel(AdasData? data, bool available) {
    return _Panel(
      title: 'DISTANCE SENSORS',
      icon: Icons.radar,
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          _DistanceReading(
            name:
                'HC-SR04  ·  ${available ? _sourceLabel(data!.hcSr04Source) : 'UNAVAILABLE'}',
            value: available ? data!.hcSr04DistanceCm : null,
            status: available ? data!.hcSr04Status : SensorStatus.unavailable,
          ),
          const Divider(color: _panelBorder, height: 18),
          _DistanceReading(
            name:
                'VL53L1X  ·  ${available ? _sourceLabel(data!.vl53l1xSource) : 'UNAVAILABLE'}',
            value: available ? data!.vl53l1xDistanceCm : null,
            status: available ? data!.vl53l1xStatus : SensorStatus.unavailable,
          ),
        ],
      ),
    );
  }

  Widget _buildMotionPanel(AdasData? data, bool available) {
    final event = !available ? 'UNAVAILABLE' : _motionLabel(data!.motionEvent);
    final eventColor = !available
        ? _secondaryText
        : data!.motionEvent == MotionEvent.none
            ? _green
            : _yellow;

    return _Panel(
      title:
          'MOTION · MPU-COMPATIBLE${available ? switch (data!.mpu6050Source) {
              SensorSource.real => ' · REAL',
              SensorSource.simulated => ' · SIMULATED',
              SensorSource.disabled => ' · DISABLED',
              SensorSource.unavailable => ' · UNAVAILABLE',
            } : ''}',
      icon: Icons.screen_rotation_alt,
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          _MetricLine(
            label: 'ACCELERATION',
            value: available
                ? _vector(data!.accelerationX, data!.accelerationY,
                    data!.accelerationZ, 'm/s²')
                : '--',
          ),
          const SizedBox(height: 9),
          _MetricLine(
            label: 'ANGULAR RATE',
            value: available
                ? _vector(data!.angularRateX, data!.angularRateY,
                    data!.angularRateZ, '°/s')
                : '--',
          ),
          const SizedBox(height: 9),
          _KeyValueLine(
            label: 'JERK MAGNITUDE',
            value: available && data!.jerkMagnitude != null
                ? '${data!.jerkMagnitude!.toStringAsFixed(2)} m/s³'
                : '--',
            valueColor: _cyan,
          ),
          const SizedBox(height: 9),
          _KeyValueLine(
            label: 'MOTION EVENT',
            value: event,
            valueColor: eventColor,
          ),
        ],
      ),
    );
  }

  Widget _buildSafetyPanel(
    AdasData? data,
    bool telemetryAvailable,
    bool transportDataAvailable,
  ) {
    return _Panel(
      title: 'SAFETY & COMMUNICATION',
      icon: Icons.health_and_safety_outlined,
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          Row(
            children: [
              Expanded(
                child: _LedIndicator(
                  label: 'GREEN',
                  state: telemetryAvailable ? data!.greenLed : LedState.unknown,
                  color: _green,
                ),
              ),
              Expanded(
                child: _LedIndicator(
                  label: data?.version == 3 ? 'BLUE' : 'YELLOW',
                  state: !telemetryAvailable
                      ? LedState.unknown
                      : data!.version == 3
                          ? data!.blueLed
                          : data!.yellowLed,
                  color: data?.version == 3 ? _cyan : _yellow,
                ),
              ),
              Expanded(
                child: _LedIndicator(
                  label: 'RED',
                  state: telemetryAvailable ? data!.redLed : LedState.unknown,
                  color: _red,
                ),
              ),
            ],
          ),
          const Divider(color: _panelBorder, height: 20),
          Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    const Text(
                      'QNX STATUS',
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: _secondaryText,
                        fontSize: 9,
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                    const SizedBox(height: 5),
                    Text(
                      !transportDataAvailable
                          ? 'UNKNOWN'
                          : data!.qnxStatus.name.toUpperCase(),
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: !transportDataAvailable
                            ? _secondaryText
                            : data!.qnxStatus == QnxNodeStatus.online
                                ? _green
                                : _red,
                        fontSize: 10,
                        fontWeight: FontWeight.w800,
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(width: 14),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    const Text(
                      'QNX → AGL',
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: _secondaryText,
                        fontSize: 9,
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                    const SizedBox(height: 5),
                    Text(
                      !transportDataAvailable || data!.qnxToAglConnected == null
                          ? 'UNKNOWN'
                          : data!.qnxToAglConnected!
                              ? 'CONNECTED'
                              : 'DISCONNECTED',
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: !transportDataAvailable
                            ? _secondaryText
                            : data!.qnxToAglConnected == true
                                ? _green
                                : _yellow,
                        fontSize: 10,
                        fontWeight: FontWeight.w800,
                      ),
                    ),
                  ],
                ),
              ),
            ],
          ),
        ],
      ),
    );
  }

  Widget _buildLatestEventPanel(AdasData? data, bool available) {
    final event = available
        ? (data!.latestEvent ?? 'No event reported')
        : 'Waiting for fresh QNX telemetry';

    return _Panel(
      title: 'LATEST EVENT',
      icon: Icons.notifications_active_outlined,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          Text(
            event,
            maxLines: 3,
            overflow: TextOverflow.ellipsis,
            style: const TextStyle(
              color: _primaryText,
              fontSize: 17,
              fontWeight: FontWeight.w700,
              height: 1.25,
            ),
          ),
          const SizedBox(height: 12),
          Text(
            available
                ? 'EVENT TIME  ${_timeText(data!.timestamp)}'
                : 'EVENT TIME  --:--:--',
            style: const TextStyle(
              color: _secondaryText,
              fontSize: 10,
              letterSpacing: 0.6,
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildFooter(AdasData? data, bool available, String transport) {
    return SizedBox(
      height: 15,
      child: Row(
        children: [
          Text(
            'QNX → AGL TELEMETRY  ·  $transport',
            style: const TextStyle(color: _secondaryText, fontSize: 9),
          ),
          const Spacer(),
          Text(
            available ? 'SEQ ${data!.sequence}' : 'SEQ --',
            style: const TextStyle(
              color: _secondaryText,
              fontSize: 9,
              fontFeatures: [FontFeature.tabularFigures()],
            ),
          ),
        ],
      ),
    );
  }
}

class _Panel extends StatelessWidget {
  final String title;
  final IconData icon;
  final Widget child;

  const _Panel({
    required this.title,
    required this.icon,
    required this.child,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      width: double.infinity,
      padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 9),
      decoration: BoxDecoration(
        color: _panel,
        borderRadius: BorderRadius.circular(11),
        border: Border.all(color: _panelBorder),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Icon(icon, color: _cyan, size: 16),
              const SizedBox(width: 6),
              Expanded(
                child: Text(
                  title,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: const TextStyle(
                    color: _primaryText,
                    fontSize: 10,
                    fontWeight: FontWeight.w800,
                    letterSpacing: 0.8,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 8),
          Expanded(child: child),
        ],
      ),
    );
  }
}

class _HeaderTag extends StatelessWidget {
  final String label;
  final Color color;

  const _HeaderTag({required this.label, required this.color});

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 7, vertical: 5),
      decoration: BoxDecoration(
        color: color.withOpacity(0.10),
        borderRadius: BorderRadius.circular(5),
        border: Border.all(color: color.withOpacity(0.4)),
      ),
      child: Text(
        label,
        style: TextStyle(
          color: color,
          fontSize: 8,
          fontWeight: FontWeight.w800,
          letterSpacing: 0.4,
        ),
      ),
    );
  }
}

class _KeyValueLine extends StatelessWidget {
  final String label;
  final String value;
  final Color valueColor;

  const _KeyValueLine({
    required this.label,
    required this.value,
    this.valueColor = _primaryText,
  });

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        Expanded(
          child: Text(
            label,
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            style: const TextStyle(
              color: _secondaryText,
              fontSize: 9,
              fontWeight: FontWeight.w600,
            ),
          ),
        ),
        const SizedBox(width: 5),
        Flexible(
          child: Text(
            value,
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            textAlign: TextAlign.right,
            style: TextStyle(
              color: valueColor,
              fontSize: 10,
              fontWeight: FontWeight.w800,
            ),
          ),
        ),
      ],
    );
  }
}

class _DistanceReading extends StatelessWidget {
  final String name;
  final double? value;
  final SensorStatus status;

  const _DistanceReading({
    required this.name,
    required this.value,
    required this.status,
  });

  @override
  Widget build(BuildContext context) {
    final statusLabel = switch (status) {
      SensorStatus.valid => 'VALID',
      SensorStatus.fault => 'FAULT',
      SensorStatus.timeout => 'TIMEOUT',
      SensorStatus.unavailable => 'UNAVAILABLE',
    };
    final statusColor = switch (status) {
      SensorStatus.valid => _green,
      SensorStatus.fault || SensorStatus.timeout => _yellow,
      SensorStatus.unavailable => _secondaryText,
    };

    return Row(
      children: [
        Expanded(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(
                name,
                style: const TextStyle(
                  color: _primaryText,
                  fontSize: 12,
                  fontWeight: FontWeight.w800,
                ),
              ),
              const SizedBox(height: 3),
              Text(
                statusLabel,
                style: TextStyle(
                  color: statusColor,
                  fontSize: 9,
                  fontWeight: FontWeight.w700,
                ),
              ),
            ],
          ),
        ),
        Text(
          status == SensorStatus.valid && value != null
              ? value!.toStringAsFixed(1)
              : '--',
          style: const TextStyle(
            color: _primaryText,
            fontSize: 25,
            fontWeight: FontWeight.w800,
            fontFeatures: [FontFeature.tabularFigures()],
          ),
        ),
        const SizedBox(width: 4),
        const Text('cm', style: TextStyle(color: _secondaryText, fontSize: 10)),
      ],
    );
  }
}

class _MetricLine extends StatelessWidget {
  final String label;
  final String value;

  const _MetricLine({required this.label, required this.value});

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          label,
          style: const TextStyle(
            color: _secondaryText,
            fontSize: 8,
            fontWeight: FontWeight.w700,
            letterSpacing: 0.5,
          ),
        ),
        const SizedBox(height: 2),
        Text(
          value,
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
          style: const TextStyle(
            color: _primaryText,
            fontSize: 10,
            fontWeight: FontWeight.w700,
            fontFeatures: [FontFeature.tabularFigures()],
          ),
        ),
      ],
    );
  }
}

class _LedIndicator extends StatelessWidget {
  final String label;
  final LedState state;
  final Color color;

  const _LedIndicator({
    required this.label,
    required this.state,
    required this.color,
  });

  @override
  Widget build(BuildContext context) {
    final isOn = state == LedState.on;
    final stateLabel = switch (state) {
      LedState.on => 'ON',
      LedState.off => 'OFF',
      LedState.unknown => '--',
    };

    return Row(
      children: [
        Container(
          width: 9,
          height: 9,
          decoration: BoxDecoration(
            shape: BoxShape.circle,
            color: isOn ? color : const Color(0xFF3A4652),
            boxShadow: isOn
                ? [BoxShadow(color: color.withOpacity(0.45), blurRadius: 7)]
                : null,
          ),
        ),
        const SizedBox(width: 6),
        Expanded(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(label,
                  style: const TextStyle(
                      color: _secondaryText,
                      fontSize: 8,
                      fontWeight: FontWeight.w700)),
              Text(stateLabel,
                  style: TextStyle(
                      color: state == LedState.unknown ? _secondaryText : color,
                      fontSize: 10,
                      fontWeight: FontWeight.w800)),
            ],
          ),
        ),
      ],
    );
  }
}

String _sensorSummary(AdasData data) {
  final hc = data.hcSr04Status == SensorStatus.valid ? 'HC OK' : 'HC ISSUE';
  final vl = data.vl53l1xStatus == SensorStatus.valid ? 'VL OK' : 'VL ISSUE';
  return '$hc  ·  $vl';
}

String _motionLabel(MotionEvent event) => switch (event) {
      MotionEvent.none => 'NONE',
      MotionEvent.jerk => 'JERK',
      MotionEvent.impact => 'IMPACT',
      MotionEvent.tilt => 'TILT',
      MotionEvent.unavailable => 'UNAVAILABLE',
    };

String _vector(double? x, double? y, double? z, String unit) {
  if (x == null || y == null || z == null) return '--';
  return 'X ${x.toStringAsFixed(1)}  Y ${y.toStringAsFixed(1)}  '
      'Z ${z.toStringAsFixed(1)} $unit';
}

String _timeText(DateTime value) {
  final local = value.toLocal();
  String two(int n) => n.toString().padLeft(2, '0');
  return '${two(local.hour)}:${two(local.minute)}:${two(local.second)}';
}

String _sourceLabel(SensorSource source) => switch (source) {
      SensorSource.real => 'REAL',
      SensorSource.simulated => 'SIMULATED',
      SensorSource.disabled => 'DISABLED',
      SensorSource.unavailable => 'UNKNOWN',
    };
