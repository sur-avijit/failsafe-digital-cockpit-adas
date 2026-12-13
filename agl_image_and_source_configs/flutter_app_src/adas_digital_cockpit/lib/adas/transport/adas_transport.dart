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

import '../models/adas_data.dart';

enum AdasTransportKind {
  simulator,
  network,
  sharedMemory,
}

abstract class AdasTransport {
  AdasTransportKind get kind;

  Stream<AdasData> get dataStream;

  Future<void> start();

  Future<void> stop();

  Future<void> dispose();
}
