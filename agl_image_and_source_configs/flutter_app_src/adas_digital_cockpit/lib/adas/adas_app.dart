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
import 'presentation/adas_dashboard.dart';

class AdasApp extends StatelessWidget {
  const AdasApp({super.key});

  @override
  Widget build(BuildContext context) {
    const background = Color(0xFF08111B);

    return MaterialApp(
      title: 'Digital Cockpit Dashboard v1.0',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.dark,
        scaffoldBackgroundColor: background,
        colorScheme: const ColorScheme.dark(
          surface: Color(0xFF111E2B),
          primary: Color(0xFF42C8F5),
          secondary: Color(0xFF42C8F5),
        ),
        fontFamily: 'Roboto',
      ),
      home: const AdasDashboard(),
    );
  }
}
