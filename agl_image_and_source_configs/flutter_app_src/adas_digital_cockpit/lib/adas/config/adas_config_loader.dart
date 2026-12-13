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

import 'dart:convert';
import 'dart:io';

import 'adas_config.dart';

class AdasConfigLoader {
  static const String configPath = '/etc/adas-dashboard/config.json';

  static Future<AdasConfig> load() async {
    try {
      final file = File(configPath);

      if (!await file.exists()) {
        stderr.writeln(
          '[ADAS] Configuration file not found: $configPath',
        );
        stderr.writeln('[ADAS] Falling back to simulator mode');

        return AdasConfig.simulatorFallback();
      }

      final contents = await file.readAsString();
      final decoded = jsonDecode(contents);

      if (decoded is! Map<String, dynamic>) {
        throw const FormatException(
          'Configuration root must be a JSON object',
        );
      }

      final config = AdasConfig.fromJson(decoded);

      stdout.writeln(
        '[ADAS] Configuration loaded: ${config.transportType}',
      );

      return config;
    } catch (error) {
      stderr.writeln('[ADAS] Configuration error: $error');
      stderr.writeln('[ADAS] Falling back to simulator mode');

      return AdasConfig.simulatorFallback();
    }
  }
}
