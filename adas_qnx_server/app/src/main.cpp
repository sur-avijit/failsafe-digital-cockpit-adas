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

using namespace adas;

int main(int argc, char* argv[])
{
  int port = DEFAULT_TCP_PORT;
  char supervisorHost[64]{};
  std::snprintf(supervisorHost, sizeof(supervisorHost), "%s",
                DEFAULT_SUPERVISOR_HOST);
  int supervisorPort = DEFAULT_SUPERVISOR_PORT;
  char supervisorToken[128] = "111111111111111111111";
  std::string supervisorTransport = "tcp";
  std::string sharedMemoryName = "shmem_adas";
  uintptr_t sharedMemoryFactoryPaddr = DEFAULT_SHM_FACTORY_PADDR;
  int sharedMemoryInterrupt = DEFAULT_SHM_INTERRUPT;

  if (argc == 2 && std::strcmp(argv[1], "--help") == 0) {
    printUsage(argv[0]);
    return EXIT_SUCCESS;
  }
  
  if (argc != 3 || std::strcmp(argv[1], "--config") != 0) {
    printUsage(argv[0]);
    std::cerr << "[CONFIG] A configuration file must be supplied using "
                 "--config <path>." << std::endl;
    return EXIT_FAILURE;
  }

  if (!loadAdasServerConfig(argv[2], port, supervisorHost,
                            sizeof(supervisorHost), supervisorPort,
                            supervisorToken, sizeof(supervisorToken),
                            supervisorTransport, sharedMemoryName,
                            sharedMemoryFactoryPaddr, sharedMemoryInterrupt)) {
    return EXIT_FAILURE;
  }

  // Block termination signals before creating worker threads. The main thread
  // waits synchronously with sigwait(), avoiding unsafe IPC calls in a signal
  // handler and avoiding a main-thread accept() that cannot be interrupted.
  sigset_t signalSet;
  sigemptyset(&signalSet);
  sigaddset(&signalSet, SIGINT);
  sigaddset(&signalSet, SIGTERM);
  const int maskRc = pthread_sigmask(SIG_BLOCK, &signalSet, nullptr);
  if (maskRc != 0) {
    std::cerr << "pthread_sigmask: " << std::strerror(maskRc) << std::endl;
    return EXIT_FAILURE;
  }

  if (!initializeGpio()) return EXIT_FAILURE;

  int serverFd = createListeningSocket(port);
  if (serverFd < 0) return EXIT_FAILURE;

  if (createQnxChannel(&g_sensorChid, &g_sensorCoid, "ChannelCreate(sensor)") != 0 ||
      createQnxChannel(&g_ipcChid, &g_ipcCoid, "ChannelCreate(IPC)") != 0 ||
      createQnxChannel(&g_watchdogChid, &g_watchdogCoid, "ChannelCreate(watchdog)") != 0) {
    close(serverFd);
    cleanupChannels();
    return EXIT_FAILURE;
  }

  if (supervisorTransport == "shared_memory" &&
        !initializeGuestSharedMemory(sharedMemoryName.c_str(),
                             sharedMemoryFactoryPaddr,
                             sharedMemoryInterrupt)) {                      
    close(serverFd);
    cleanupChannels();
    return EXIT_FAILURE;
  }

  pthread_t ipcTid{};
  pthread_t sensorTid{};
  pthread_t watchdogTid{};
  pthread_t tcpTid{};
  pthread_t supervisorTid{};
  pthread_t shmIrqTid{};
  pthread_t vl53Tid{};
  pthread_t mpuTid{};

  // Declare before startup_failure jumps so no goto crosses initialization.
  SupervisorClientConfig supervisorConfig{};
  static SupervisorClientConfig supervisorConfigStorage{};
  bool ipcStarted = false;
  bool sensorStarted = false;
  bool watchdogStarted = false;
  bool tcpStarted = false;
  bool supervisorStarted = false;
  bool shmIrqStarted = false;
  bool vl53Started = false;
  bool mpuStarted = false;

  if (supervisorTransport == "shared_memory") {
    const int rc = pthread_create(&shmIrqTid, 
                                   nullptr,
                                   guestShmInterruptThread, 
                                   nullptr);
    if (rc != 0) {
      std::cerr << "pthread_create(shared-memory IRQ): "
                << std::strerror(rc) << std::endl;
      cleanupGuestSharedMemory();
      close(serverFd);
      cleanupChannels();
      return EXIT_FAILURE;
    }
    shmIrqStarted = true;
  }

  // I2C worker is deliberately independent of the SCHED_FIFO sensor producer.
  {
    const int rc = pthread_create(&vl53Tid, 
                                   nullptr, 
                                   vl53l1xWorkerThread, 
                                   nullptr);
    if (rc != 0) {
      std::cerr << "pthread_create(VL53L1X worker): " << std::strerror(rc)
                << std::endl;
      goto startup_failure;
    }
  }
  vl53Started = true;

  {
    const int rc = pthread_create(&mpuTid, 
                                   nullptr, 
                                   mpuWorkerThread, 
                                   nullptr);
    if (rc != 0) {
      std::cerr << "pthread_create(MPU worker): " << std::strerror(rc)
                << std::endl;
      goto startup_failure;
    }
  }
  mpuStarted = true;

  // Start the IPC receiver before the producer so MsgSend always has a server.
  {
    const int rc = pthread_create(&ipcTid, 
                                   nullptr, 
                                   ipcReceiverThread, 
                                   nullptr);
    if (rc != 0) {
      std::cerr << "pthread_create(IPC receiver): " << std::strerror(rc)
                << std::endl;
      goto startup_failure;
    }
  }
  ipcStarted = true;

  if (createRealtimeThread( &sensorTid, 
                            sensorProducerThread, 
                            nullptr, 
                            25,
                            "Sensor producer") != 0) {
    goto startup_failure;
  }
  sensorStarted = true;

  if (createRealtimeThread( &watchdogTid, 
                            bootWatchdogThread, 
                            nullptr, 
                            20,
                            "Boot watchdog") != 0) {
    goto startup_failure;
  }
  watchdogStarted = true;

  {
    const int rc = pthread_create(&tcpTid, 
                                   nullptr, 
                                   tcpPublisherThread,
                                  &serverFd);
    if (rc != 0) {
      std::cerr << "pthread_create(TCP publisher): " << std::strerror(rc)
                << std::endl;
      goto startup_failure;
    }
  }
  tcpStarted = true;

  std::snprintf(supervisorConfig.host, sizeof(supervisorConfig.host), "%s", supervisorHost);
  supervisorConfig.port = supervisorPort;
  std::snprintf(supervisorConfig.token, sizeof(supervisorConfig.token), "%s", supervisorToken);
  supervisorConfig.sharedMemory = (supervisorTransport == "shared_memory");
  // Config is copied by the thread before returning; keep it alive until join.
  supervisorConfigStorage = supervisorConfig;
  {
    const int rc = pthread_create(&supervisorTid, 
                                   nullptr,
                                   hostSupervisorClientThread, 
                                   &supervisorConfigStorage);
    if (rc != 0) {
      std::cerr << "pthread_create(Host Supervisor client): " << std::strerror(rc)
                << std::endl;
      goto startup_failure;
    }
  }
  supervisorStarted = true;

  std::cout << "QNX SDP 8.0 ADAS server v1.1 listening on TCP port " << port
            << std::endl;
  std::cout << "HC-SR04 real GPIO17/27; LEDs active-high: BLUE=GPIO23, RED=GPIO24, GREEN=GPIO25." << std::endl;
  std::cout << "VL53L1X and MPU-compatible IMU real via independent /dev/i2c1 workers. Sensor period: " << SENSOR_PERIOD_MS
            << " ms; producer: SCHED_FIFO priority 25; watchdog: "
            << "SCHED_FIFO priority 20." << std::endl;
  std::cout << "Fusion uses the nearest valid distance; worsening transitions "
            << "are immediate and recovery requires two consecutive samples."
            << std::endl;
  std::cout << "Heartbeat monitoring and automatic AGL VM restart are disabled."
            << std::endl;
  if (supervisorConfig.sharedMemory) {
    std::cout << "Host Supervisor reporting: shared memory region '"
              << sharedMemoryName << "' (factory=0x" << std::hex
              << sharedMemoryFactoryPaddr << std::dec << ", interrupt="
              << sharedMemoryInterrupt << ")." << std::endl;
  } 
  else {
    std::cout << "Host Supervisor reporting: TCP " << supervisorHost << ":"
              << supervisorPort << " (COCKPIT_STATUS only; no recovery command is sent)."
              << std::endl;
  }
  std::cout << "Press Ctrl+C to stop." << std::endl;

  {
    int caughtSignal = 0;
    const int waitRc = sigwait(&signalSet, &caughtSignal);
    if (waitRc != 0) {
      std::cerr << "sigwait: " << std::strerror(waitRc) << std::endl;
    } 
    else {
      std::cout << "Received signal " << caughtSignal
                << "; shutting down..." << std::endl;
    }
  }

  g_running.store(false);
  g_snapshotChanged.notify_all();
  if (vl53Started) pthread_join(vl53Tid, nullptr);
  if (mpuStarted) pthread_join(mpuTid, nullptr);

  // Stop producer and watchdog first. Keep IPC receiver alive until producer
  // has returned from any outstanding synchronous MsgSend().
  if (g_sensorCoid != -1) {
    MsgSendPulse(g_sensorCoid, -1, PULSE_CODE_STOP, 0);
  }
  if (g_watchdogCoid != -1) {
    MsgSendPulse(g_watchdogCoid, -1, PULSE_CODE_STOP, 0);
  }
  if (sensorStarted) pthread_join(sensorTid, nullptr);
  if (watchdogStarted) pthread_join(watchdogTid, nullptr);

  // Now no producer can be inside MsgSend(), so stop the IPC receiver.
  if (g_ipcCoid != -1) MsgSendPulse(g_ipcCoid, -1, PULSE_CODE_STOP, 0);
  if (ipcStarted) pthread_join(ipcTid, nullptr);
  if (tcpStarted) pthread_join(tcpTid, nullptr);
  if (supervisorStarted) pthread_join(supervisorTid, nullptr);
  if (shmIrqStarted) {
    stopGuestShmInterruptThread();
    pthread_join(shmIrqTid, nullptr);
  }
  cleanupGuestSharedMemory();

  setGpioLevel(PIN_TRIG, false);
  setLeds(false, false, false);
  close(serverFd);
  cleanupChannels();
  std::cout << "ADAS QNX server stopped cleanly." << std::endl;
  return EXIT_SUCCESS;


startup_failure:

  g_running.store(false);
  g_snapshotChanged.notify_all();
  if (vl53Started) pthread_join(vl53Tid, nullptr);
  if (mpuStarted) pthread_join(mpuTid, nullptr);
  if (g_sensorCoid != -1) MsgSendPulse(g_sensorCoid, -1, PULSE_CODE_STOP, 0);
  if (g_watchdogCoid != -1) MsgSendPulse(g_watchdogCoid, -1, PULSE_CODE_STOP, 0);
  if (sensorStarted) pthread_join(sensorTid, nullptr);
  if (watchdogStarted) pthread_join(watchdogTid, nullptr);
  if (g_ipcCoid != -1) MsgSendPulse(g_ipcCoid, -1, PULSE_CODE_STOP, 0);
  if (ipcStarted) pthread_join(ipcTid, nullptr);
  if (tcpStarted) pthread_join(tcpTid, nullptr);
  if (supervisorStarted) pthread_join(supervisorTid, nullptr);
  if (shmIrqStarted) {
    stopGuestShmInterruptThread();
    pthread_join(shmIrqTid, nullptr);
  }
  cleanupGuestSharedMemory();
  setGpioLevel(PIN_TRIG, false);
  setLeds(false, false, false);
  close(serverFd);
  cleanupChannels();
  
  return EXIT_FAILURE;
}


