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
import 'dart:convert';
import 'dart:io';

import '../models/adas_data.dart';
import 'adas_transport.dart';

/// TCP client for Digital Cockpit Dashboard v1.2.
///
/// Wire protocol: newline-delimited JSON (NDJSON), schema versions 2 and 3.
/// Schema v3 adds explicit sensor sources and the physical blue LED field.
class AdasTcpTransport implements AdasTransport {
  final String host;
  final int port;
  final Duration reconnectDelay;
  final Duration connectTimeout;

  AdasTcpTransport({
    required this.host,
    required this.port,
    this.reconnectDelay = const Duration(seconds: 3),
    this.connectTimeout = const Duration(seconds: 3),
  });

  final StreamController<AdasData> _controller =
      StreamController<AdasData>.broadcast();

  Socket? _socket;
  StreamSubscription<String>? _subscription;
  Timer? _reconnectTimer;

  bool _started = false;
  bool _disposed = false;

  @override
  AdasTransportKind get kind => AdasTransportKind.network;

  @override
  Stream<AdasData> get dataStream => _controller.stream;

  @override
  Future<void> start() async {
    if (_started || _disposed) return;
    _started = true;
    await _connect();
  }

  Future<void> _connect() async {
    if (!_started || _disposed || _socket != null) return;

    try {
      final socket = await Socket.connect(
        host,
        port,
        timeout: connectTimeout,
      );

      if (!_started || _disposed) {
        socket.destroy();
        return;
      }

      _socket = socket;
      _subscription =
          utf8.decoder.bind(socket).transform(const LineSplitter()).listen(
                _handleMessage,
                onError: _handleError,
                onDone: _handleDisconnect,
                cancelOnError: true,
              );
    } catch (error) {
      _handleError(error);
      _scheduleReconnect();
    }
  }

  void _handleMessage(String line) {
    if (line.trim().isEmpty) return;

    try {
      final decoded = jsonDecode(line);
      if (decoded is! Map<String, dynamic>) {
        throw const FormatException('Expected a JSON object');
      }

      final data = _decodeAdasData(decoded);
      _controller.add(data);
    } catch (error) {
      // Reject the complete malformed snapshot; never publish partial data.
      _controller.addError(
        FormatException('Invalid ADAS message: $error'),
      );
    }
  }

  AdasData _decodeAdasData(Map<String, dynamic> json) {
    final version = _readInt(json, 'version');
    if (version != 2 && version != 3) {
      throw FormatException(
        'Unsupported telemetry schema version: $version (supported: 2, 3)',
      );
    }

    final severity = _parseSeverity(_readString(json, 'severity'));
    final hcStatus = _parseSensorStatus(_readString(json, 'hcSr04Status'));
    final vlStatus = _parseSensorStatus(_readString(json, 'vl53l1xStatus'));
    final qnxStatus = _parseQnxStatus(_readString(json, 'qnxStatus'));
    final hcDistance = _readNullableDouble(json, 'hcSr04DistanceCm');
    final vlDistance = _readNullableDouble(json, 'vl53l1xDistanceCm');

    // Enforce source/status/value consistency. In particular, the disabled
    // VL53L1X must never be presented as a valid measurement.
    final hcSource = version >= 3
        ? _parseSensorSource(_readString(json, 'hcSr04Source'))
        : SensorSource.unavailable;
    final vlSource = version >= 3
        ? _parseSensorSource(_readString(json, 'vl53l1xSource'))
        : SensorSource.unavailable;
    final motionSource = version >= 3
        ? _parseSensorSource(_readString(json, 'mpu6050Source'))
        : SensorSource.unavailable;

    if (hcStatus == SensorStatus.valid && hcDistance == null) {
      throw const FormatException('Valid HC-SR04 status requires a distance');
    }
    if (hcStatus != SensorStatus.valid && hcDistance != null) {
      throw const FormatException(
          'Invalid HC-SR04 status requires null distance');
    }
    if (version >= 3 && hcSource != SensorSource.real) {
      throw const FormatException('Schema v3 HC-SR04 source must be real');
    }
    if (version >= 3 &&
        vlSource == SensorSource.disabled &&
        (vlStatus != SensorStatus.unavailable || vlDistance != null)) {
      throw const FormatException(
        'Disabled VL53L1X must be unavailable with null distance',
      );
    }
    // Schema v3 originally reported simulated MPU data. The QNX v4.1.x
    // server now reports physical IMU samples, so both sources are valid.
    // The model already carries SensorSource.real and SensorSource.simulated.
    if (version >= 3 &&
        motionSource != SensorSource.real &&
        motionSource != SensorSource.simulated) {
      throw const FormatException(
        'Schema v3 IMU source must be real or simulated',
      );
    }

    final blueLed = version >= 3
        ? _parseLedState(_readString(json, 'blueLed'))
        : LedState.unknown;
    final yellowLed = version == 2
        ? _parseLedState(_readString(json, 'yellowLed'))
        : LedState.unknown;

    return AdasData(
      version: version,
      sequence: _readInt(json, 'sequence'),
      timestamp: DateTime.parse(_readString(json, 'timestamp')),

      // Legacy model members remain populated for existing consumers.
      systemStatus: _legacySystemStatus(qnxStatus),
      fcw: _legacyWarningStatus(severity),
      ldw: AdasWarningStatus.unavailable,
      pedestrian: PedestrianStatus.unavailable,
      blindSpotLeft: AdasWarningStatus.unavailable,
      blindSpotRight: AdasWarningStatus.unavailable,
      objectCount: 0,

      severity: severity,
      hcSr04DistanceCm: hcDistance,
      hcSr04Status: hcStatus,
      hcSr04Source: hcSource,
      vl53l1xDistanceCm: vlDistance,
      vl53l1xStatus: vlStatus,
      vl53l1xSource: vlSource,
      mpu6050Source: motionSource,

      accelerationX: _readDouble(json, 'accelerationX'),
      accelerationY: _readDouble(json, 'accelerationY'),
      accelerationZ: _readDouble(json, 'accelerationZ'),
      angularRateX: _readDouble(json, 'angularRateX'),
      angularRateY: _readDouble(json, 'angularRateY'),
      angularRateZ: _readDouble(json, 'angularRateZ'),
      jerkMagnitude: _readDouble(json, 'jerkMagnitude'),
      motionEvent: _parseMotionEvent(_readString(json, 'motionEvent')),

      greenLed: _parseLedState(_readString(json, 'greenLed')),
      blueLed: blueLed,
      yellowLed: yellowLed,
      redLed: _parseLedState(_readString(json, 'redLed')),

      qnxStatus: qnxStatus,
      qnxToAglConnected: _readBool(json, 'qnxToAglConnected'),
      latestEvent: _readString(json, 'latestEvent'),
    );
  }

  int _readInt(Map<String, dynamic> json, String key) {
    final value = json[key];
    if (value is int) return value;
    throw FormatException('Field "$key" must be an integer');
  }

  double _readDouble(Map<String, dynamic> json, String key) {
    final value = json[key];
    if (value is num) return value.toDouble();
    throw FormatException('Field "$key" must be numeric');
  }

  double? _readNullableDouble(Map<String, dynamic> json, String key) {
    final value = json[key];
    if (value == null) return null;
    if (value is num) return value.toDouble();
    throw FormatException('Field "$key" must be numeric or null');
  }

  String _readString(Map<String, dynamic> json, String key) {
    final value = json[key];
    if (value is String) return value;
    throw FormatException('Field "$key" must be a string');
  }

  bool _readBool(Map<String, dynamic> json, String key) {
    final value = json[key];
    if (value is bool) return value;
    throw FormatException('Field "$key" must be a boolean');
  }

  AdasSeverity _parseSeverity(String value) {
    switch (value) {
      case 'clear':
        return AdasSeverity.clear;
      case 'caution':
        return AdasSeverity.caution;
      case 'critical':
        return AdasSeverity.critical;
      case 'unavailable':
        return AdasSeverity.unavailable;
      default:
        throw FormatException('Unknown severity: $value');
    }
  }

  SensorStatus _parseSensorStatus(String value) {
    switch (value) {
      case 'valid':
        return SensorStatus.valid;
      case 'fault':
        return SensorStatus.fault;
      case 'timeout':
        return SensorStatus.timeout;
      case 'unavailable':
        return SensorStatus.unavailable;
      default:
        throw FormatException('Unknown sensor status: $value');
    }
  }

  SensorSource _parseSensorSource(String value) {
    switch (value) {
      case 'real':
        return SensorSource.real;
      case 'simulated':
        return SensorSource.simulated;
      case 'disabled':
        return SensorSource.disabled;
      case 'unavailable':
        return SensorSource.unavailable;
      default:
        throw FormatException('Unknown sensor source: $value');
    }
  }

  MotionEvent _parseMotionEvent(String value) {
    switch (value) {
      case 'none':
        return MotionEvent.none;
      case 'jerk':
        return MotionEvent.jerk;
      case 'impact':
        return MotionEvent.impact;
      case 'tilt':
        return MotionEvent.tilt;
      case 'unavailable':
        return MotionEvent.unavailable;
      default:
        throw FormatException('Unknown motion event: $value');
    }
  }

  LedState _parseLedState(String value) {
    switch (value) {
      case 'on':
        return LedState.on;
      case 'off':
        return LedState.off;
      case 'unknown':
        return LedState.unknown;
      default:
        throw FormatException('Unknown LED state: $value');
    }
  }

  QnxNodeStatus _parseQnxStatus(String value) {
    switch (value) {
      case 'online':
        return QnxNodeStatus.online;
      case 'offline':
        return QnxNodeStatus.offline;
      case 'unknown':
        return QnxNodeStatus.unknown;
      default:
        throw FormatException('Unknown QNX status: $value');
    }
  }

  AdasSystemStatus _legacySystemStatus(QnxNodeStatus status) {
    switch (status) {
      case QnxNodeStatus.online:
        return AdasSystemStatus.active;
      case QnxNodeStatus.offline:
        return AdasSystemStatus.inactive;
      case QnxNodeStatus.unknown:
        return AdasSystemStatus.unavailable;
    }
  }

  AdasWarningStatus _legacyWarningStatus(AdasSeverity severity) {
    switch (severity) {
      case AdasSeverity.clear:
        return AdasWarningStatus.clear;
      case AdasSeverity.caution:
      case AdasSeverity.critical:
        return AdasWarningStatus.warning;
      case AdasSeverity.unavailable:
        return AdasWarningStatus.unavailable;
    }
  }

  void _handleError(Object error) {
    if (_disposed) return;
    _controller.addError(error);
    _handleDisconnect();
  }

  void _handleDisconnect() {
    if (_disposed) return;

    _socket?.destroy();
    _socket = null;

    unawaited(_subscription?.cancel());
    _subscription = null;

    _scheduleReconnect();
  }

  void _scheduleReconnect() {
    if (!_started || _disposed || _reconnectTimer != null) return;

    _reconnectTimer = Timer(reconnectDelay, () {
      _reconnectTimer = null;
      unawaited(_connect());
    });
  }

  @override
  Future<void> stop() async {
    _started = false;

    _reconnectTimer?.cancel();
    _reconnectTimer = null;

    await _subscription?.cancel();
    _subscription = null;

    _socket?.destroy();
    _socket = null;
  }

  @override
  Future<void> dispose() async {
    if (_disposed) return;
    _disposed = true;
    await stop();
    await _controller.close();
  }
}
