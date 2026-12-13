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

import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../models/adas_data.dart';
import '../config/adas_config.dart';
import '../transport/adas_simulator.dart';
import '../transport/adas_tcp_transport.dart';
import '../transport/adas_transport.dart';

class AdasState {
  final AdasData? data;
  final AdasTransportKind transportKind;
  final bool connected;
  final bool stale;
  final String? error;
  final DateTime? lastReceivedAt;

  const AdasState({
    this.data,
    this.transportKind = AdasTransportKind.simulator,
    this.connected = false,
    this.stale = true,
    this.error,
    this.lastReceivedAt,
  });

  AdasState copyWith({
    AdasData? data,
    bool? connected,
    bool? stale,
    String? error,
    DateTime? lastReceivedAt,
  }) {
    return AdasState(
      data: data ?? this.data,
      transportKind: transportKind,
      connected: connected ?? this.connected,
      stale: stale ?? this.stale,
      error: error,
      lastReceivedAt: lastReceivedAt ?? this.lastReceivedAt,
    );
  }
}

final adasConfigProvider = Provider<AdasConfig>((ref) {
  throw UnimplementedError(
    'AdasConfig must be supplied during application startup',
  );
});

final adasTransportProvider = Provider<AdasTransport>((ref) {
  final config = ref.watch(adasConfigProvider);

  late final AdasTransport transport;

  switch (config.transportType) {
    case 'tcp':
      transport = AdasTcpTransport(
        host: config.tcpHost,
        port: config.tcpPort,
        reconnectDelay: Duration(
          seconds: config.reconnectIntervalSeconds,
        ),
        connectTimeout: Duration(
          seconds: config.connectTimeoutSeconds,
        ),
      );
      break;

    case 'simulator':
      transport = AdasSimulatorTransport();
      break;

    default:
      throw StateError(
        'Unsupported ADAS transport: ${config.transportType}',
      );
  }

  ref.onDispose(() {
    unawaited(transport.dispose());
  });

  return transport;
});

final adasProvider = StateNotifierProvider<AdasController, AdasState>((ref) {
  final transport = ref.watch(adasTransportProvider);
  final controller = AdasController(
    transport,
    staleTimeout: Duration(seconds: ref.watch(adasConfigProvider).staleTimeoutSeconds),
  );

  ref.onDispose(controller.dispose);

  return controller;
});

class AdasController extends StateNotifier<AdasState> {
  final AdasTransport _transport;
  final Duration _staleTimeout;

  StreamSubscription<AdasData>? _subscription;
  Timer? _freshnessTimer;

  AdasController(this._transport, {Duration staleTimeout = const Duration(seconds: 2)})
      : _staleTimeout = staleTimeout,
        super(
          AdasState(transportKind: _transport.kind),
        );

  Future<void> start() async {
    if (state.connected) return;

    state = AdasState(
      transportKind: _transport.kind,
    );

    _subscription = _transport.dataStream.listen(
      (data) {
        final receivedAt = DateTime.now();

        state = AdasState(
          data: data,
          transportKind: _transport.kind,
          connected: true,
          stale: false,
          lastReceivedAt: receivedAt,
        );
      },
      onError: (Object error) {
        state = AdasState(
          transportKind: _transport.kind,
          error: error.toString(),
        );
      },
    );

    _freshnessTimer = Timer.periodic(
      const Duration(milliseconds: 500),
      (_) {
        final last = state.lastReceivedAt;

        if (last != null &&
            DateTime.now().difference(last) > _staleTimeout &&
            !state.stale) {
          state = state.copyWith(stale: true);
        }
      },
    );

    try {
      await _transport.start();
    } catch (error) {
      state = AdasState(
        transportKind: _transport.kind,
        error: error.toString(),
      );
    }
  }

  Future<void> stop() async {
    _freshnessTimer?.cancel();
    _freshnessTimer = null;

    await _subscription?.cancel();
    _subscription = null;

    await _transport.stop();

    state = AdasState(
      transportKind: _transport.kind,
    );
  }

  @override
  void dispose() {
    _freshnessTimer?.cancel();
    _subscription?.cancel();
    unawaited(_transport.stop());
    super.dispose();
  }
}
