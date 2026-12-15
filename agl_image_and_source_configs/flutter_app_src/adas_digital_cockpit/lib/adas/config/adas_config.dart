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

class AdasConfig {
  final String transportType;
  final String tcpHost;
  final int tcpPort;
  final int reconnectIntervalSeconds;
  final int connectTimeoutSeconds;
  final int staleTimeoutSeconds;

  const AdasConfig({
    required this.transportType,
    required this.tcpHost,
    required this.tcpPort,
    required this.reconnectIntervalSeconds,
    required this.connectTimeoutSeconds,
    required this.staleTimeoutSeconds,
  });

  factory AdasConfig.fromJson(Map<String, dynamic> json) {
  
    final transport = _asMap(json['transport'], 'transport');
    final tcp = _asMap(transport['tcp'], 'transport.tcp');
    final data = _asMap(json['data'], 'data');
    final type = transport['type'];

    if (type != 'tcp' && type != 'simulator') {
      throw FormatException(
        'transport.type must be "tcp" or "simulator"',
      );
    }

    final config = AdasConfig(
      transportType: type as String,
      tcpHost: _readString(tcp, 'host'),
      tcpPort: _readInt(tcp, 'port'),
      reconnectIntervalSeconds: _readInt(tcp, 'reconnectIntervalSeconds'),
      connectTimeoutSeconds: _readInt(tcp, 'connectTimeoutSeconds'),
      staleTimeoutSeconds: _readInt(data, 'staleTimeoutSeconds'),
    );

    if (config.tcpHost.trim().isEmpty) {
      throw const FormatException('TCP host cannot be empty');
    }

    if (config.tcpPort < 1 || config.tcpPort > 65535) {
      throw const FormatException('TCP port must be between 1 and 65535');
    }

    if (config.reconnectIntervalSeconds < 1 ||
        config.connectTimeoutSeconds < 1 ||
        config.staleTimeoutSeconds < 1) {
      throw const FormatException('Timeout values must be positive');
    }

    return config;
  }

  static Map<String, dynamic> _asMap(Object? value, String name) {
    if (value is Map<String, dynamic>) return value;
    throw FormatException('Expected JSON object: $name');
  }

  static String _readString(Map<String, dynamic> json, String key) {
    final value = json[key];
    if (value is String) return value;
    throw FormatException('$key must be a string');
  }

  static int _readInt(Map<String, dynamic> json, String key) {
    final value = json[key];
    if (value is int) return value;
    throw FormatException('$key must be an integer');
  }

  factory AdasConfig.simulatorFallback() {
    return const AdasConfig(
      transportType: 'simulator',
      tcpHost: '127.0.0.1',
      tcpPort: 5000,
      reconnectIntervalSeconds: 3,
      connectTimeoutSeconds: 3,
      staleTimeoutSeconds: 2,
    );
  }
}
