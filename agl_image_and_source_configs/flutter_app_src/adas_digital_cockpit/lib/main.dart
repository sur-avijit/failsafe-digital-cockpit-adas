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

import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import 'adas/adas_app.dart';
import 'adas/config/adas_config_loader.dart';
import 'adas/providers/adas_provider.dart';

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();

  // Load ADAS runtime configuration.
  final config = await AdasConfigLoader.load();

  // Start the application with the loaded configuration.
  runApp(
    ProviderScope(
      overrides: [
        adasConfigProvider.overrideWithValue(config),
      ],
      child: const AdasApp(),
    ),
  );
}
