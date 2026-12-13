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

#include "adas_server.hpp"

namespace adas {

GuestShmContext g_guestShm{};

int g_sensorChid = -1;
int g_sensorCoid = -1;
int g_ipcChid = -1;
int g_ipcCoid = -1;
int g_watchdogChid = -1;
int g_watchdogCoid = -1;

std::atomic<bool> g_running{true};
std::atomic<bool> g_clientConnected{false};
std::atomic<bool> g_aglEverConnected{false};
std::atomic<uint64_t> g_lastAglActivityMs{0};

std::mutex g_snapshotMutex;
std::condition_variable g_snapshotChanged;
AdasSnapshot g_latestSnapshot{};
uint64_t g_snapshotGeneration = 0;
bool g_haveSnapshot = false;

std::mutex g_vl53Mutex;
Vl53Reading g_vl53Reading{};

std::mutex g_mpuMutex;
MpuReading g_mpuReading{};

uintptr_t g_gpioBase = 0;
uint64_t g_cyclesPerSecond = 0;
int g_mpuFd = -1;

} // namespace adas
