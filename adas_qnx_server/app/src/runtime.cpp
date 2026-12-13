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

void* bootWatchdogThread(void*) {
  struct sigevent event{};
  SIGEV_PULSE_INIT(&event, g_watchdogCoid, SIGEV_PULSE_PRIO_INHERIT,
                   PULSE_CODE_WATCHDOG_TIMER, 0);

  timer_t timerId{};
  if (timer_create(CLOCK_MONOTONIC, &event, &timerId) == -1) {
    std::perror("[WATCHDOG] timer_create");
    return nullptr;
  }

  struct itimerspec timerSpec{};
  timerSpec.it_value.tv_nsec = WATCHDOG_PERIOD_MS * 1000000L;
  timerSpec.it_interval = timerSpec.it_value;
  if (timer_settime(timerId, 0, &timerSpec, nullptr) == -1) {
    std::perror("[WATCHDOG] timer_settime");
    timer_delete(timerId);
    return nullptr;
  }

  const uint64_t startMs = monotonicMs();
  bool warningPrinted = false;
  struct _pulse pulse{};

  while (g_running.load()) {
    const int rcvid = MsgReceivePulse(g_watchdogChid, &pulse, sizeof(pulse),
                                      nullptr);
    if (rcvid == -1) {
      if (errno == EINTR) continue;
      std::perror("[WATCHDOG] MsgReceivePulse");
      break;
    }
    if (rcvid != 0) continue;
    if (pulse.code == PULSE_CODE_STOP) break;
    if (pulse.code != PULSE_CODE_WATCHDOG_TIMER) continue;

    if (!g_aglEverConnected.load() && !warningPrinted &&
        monotonicMs() - startMs >= AGL_BOOT_GRACE_MS) {
      std::cerr << "[WATCHDOG] AGL has not connected within the "
                << AGL_BOOT_GRACE_MS
                << " ms boot grace period. No VM restart will be requested."
                << std::endl;
      warningPrinted = true;
    }

    // Future extension point: heartbeat timeout and host restart remain
    // disabled until Flutter heartbeat and authenticated supervisor exist.
    if (ENABLE_HEARTBEAT_MONITOR || ENABLE_HOST_VM_RESTART) {
      (void)g_lastAglActivityMs.load();
    }
  }

  timer_delete(timerId);
  return nullptr;
}

int createListeningSocket(int port) {
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    std::perror("[TCP] socket");
    return -1;
  }

  const int reuse = 1;
  if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1) {
    std::perror("[TCP] setsockopt(SO_REUSEADDR)");
    close(fd);
    return -1;
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = htons(static_cast<uint16_t>(port));

  if (bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == -1) {
    std::perror("[TCP] bind");
    close(fd);
    return -1;
  }
  if (listen(fd, 5) == -1) {
    std::perror("[TCP] listen");
    close(fd);
    return -1;
  }
  return fd;
}

int createQnxChannel(int* chid, 
                     int* coid, 
                     const char* name) {

  *chid = ChannelCreate(_NTO_CHF_DISCONNECT);
  if (*chid == -1) {
    std::perror(name);
    return -1;
  }
  *coid = ConnectAttach(0, 0, *chid, _NTO_SIDE_CHANNEL, 0);
  if (*coid == -1) {
    std::perror("ConnectAttach");
    ChannelDestroy(*chid);
    *chid = -1;
    return -1;
  }
  return 0;
}

int createRealtimeThread(pthread_t* tid, 
                         void* (*entry)(void*), 
                         void* arg,
                         int priority, 
                         const char* name) {
                         
  pthread_attr_t attr;
  int rc = pthread_attr_init(&attr);
  if (rc != 0) {
    std::cerr << name << ": pthread_attr_init: " << std::strerror(rc)
              << std::endl;
    return -1;
  }

  rc = pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
  if (rc == 0) rc = pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
  struct sched_param param{};
  param.sched_priority = priority;
  if (rc == 0) rc = pthread_attr_setschedparam(&attr, &param);
  if (rc == 0) rc = pthread_create(tid, &attr, entry, arg);
  pthread_attr_destroy(&attr);

  if (rc != 0) {
    std::cerr << name << ": unable to create SCHED_FIFO thread at priority "
              << priority << ": " << std::strerror(rc)
              << " (check priority range and process privileges)" << std::endl;
    return -1;
  }
  return 0;
}


void cleanupChannels() {

  if (g_sensorCoid != -1) { ConnectDetach(g_sensorCoid); }
  if (g_sensorChid != -1) { ChannelDestroy(g_sensorChid); }
  if (g_ipcCoid != -1)  { ConnectDetach(g_ipcCoid); }
  if (g_ipcChid != -1) { ChannelDestroy(g_ipcChid); }
  if (g_watchdogCoid != -1) { ConnectDetach(g_watchdogCoid); }
  if (g_watchdogChid != -1) { ChannelDestroy(g_watchdogChid); }
}



} // namespace adas
