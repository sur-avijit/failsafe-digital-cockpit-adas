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

// Independent TCP client for the QNX Hypervisor Host Supervisor.
// This thread is deliberately non-critical: failure to reach the host never
// blocks sensor acquisition, QNX IPC, or the Flutter telemetry publisher.
bool initializeGuestSharedMemory(const char* regionName,
                                 uintptr_t factoryPaddr,
                                 int interruptVector) {
  if (ThreadCtl(_NTO_TCTL_IO, nullptr) == -1) {
    std::perror("[SHMEM] ThreadCtl(_NTO_TCTL_IO)");
    return false;
  }

  void* factoryMap = mmap(nullptr, GUEST_SHM_PAGE_SIZE_V50,
      PROT_READ | PROT_WRITE, MAP_SHARED | MAP_PHYS, NOFD,
      static_cast<off_t>(factoryPaddr));
  if (factoryMap == MAP_FAILED) {
    std::perror("[SHMEM] mmap(factory)");
    return false;
  }
  g_guestShm.factory =
      static_cast<volatile guest_shm_factory*>(factoryMap);

  if (g_guestShm.factory->signature != GUEST_SHM_SIGNATURE) {
    std::cerr << "[SHMEM] Factory signature mismatch: 0x" << std::hex
              << g_guestShm.factory->signature << " expected 0x"
              << GUEST_SHM_SIGNATURE << std::dec << std::endl;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }

  g_guestShm.channel = ChannelCreate_r(0);
  if (g_guestShm.channel < 0) {
    std::cerr << "[SHMEM] ChannelCreate failed: "
              << std::strerror(-g_guestShm.channel) << std::endl;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }
  g_guestShm.connection = ConnectAttach_r(
      0, 0, g_guestShm.channel, _NTO_SIDE_CHANNEL, 0);
  if (g_guestShm.connection < 0) {
    std::cerr << "[SHMEM] ConnectAttach failed: "
              << std::strerror(-g_guestShm.connection) << std::endl;
    ChannelDestroy(g_guestShm.channel);
    g_guestShm.channel = -1;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }

  g_guestShm.interrupt = interruptVector >= 0
      ? interruptVector : static_cast<int>(g_guestShm.factory->vector);
  struct sigevent event{};
  SIGEV_PULSE_INIT(&event, g_guestShm.connection, -1,
                   PULSE_CODE_SHM_IRQ, nullptr);
  g_guestShm.interruptId = InterruptAttachEvent(
      g_guestShm.interrupt, &event, _NTO_INTR_FLAGS_TRK_MSK);
  if (g_guestShm.interruptId == -1) {
    std::perror("[SHMEM] InterruptAttachEvent");
    ConnectDetach(g_guestShm.connection);
    ChannelDestroy(g_guestShm.channel);
    g_guestShm.connection = -1;
    g_guestShm.channel = -1;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }

  const size_t nameLen = std::strlen(regionName);
  if (nameLen == 0 || nameLen >= GUEST_SHM_MAX_NAME) {
    std::cerr << "[SHMEM] Region name must contain 1-31 characters."
              << std::endl;
    InterruptDetach(g_guestShm.interruptId);
    ConnectDetach(g_guestShm.connection);
    ChannelDestroy(g_guestShm.channel);
    g_guestShm.interruptId = -1;
    g_guestShm.connection = -1;
    g_guestShm.channel = -1;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }

  for (size_t i = 0; i < GUEST_SHM_MAX_NAME; ++i)
    g_guestShm.factory->name[i] = '\0';
  for (size_t i = 0; i < nameLen; ++i)
    g_guestShm.factory->name[i] = regionName[i];

  // Writing factory->size requests creation or attachment to this region.
  guest_shm_create(g_guestShm.factory, GUEST_SHM_MAX_CLIENTS);
  if (g_guestShm.factory->status != GSS_OK) {
    std::cerr << "[SHMEM] Region creation/attachment failed; status="
              << g_guestShm.factory->status << std::endl;
    InterruptDetach(g_guestShm.interruptId);
    ConnectDetach(g_guestShm.connection);
    ChannelDestroy(g_guestShm.channel);
    g_guestShm.interruptId = -1;
    g_guestShm.connection = -1;
    g_guestShm.channel = -1;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }

  g_guestShm.pages = g_guestShm.factory->size;
  if (g_guestShm.pages == 0 || g_guestShm.pages > 256U) {
    std::cerr << "[SHMEM] Invalid actual shared-memory page count: "
              << g_guestShm.pages << std::endl;
    InterruptDetach(g_guestShm.interruptId);
    ConnectDetach(g_guestShm.connection);
    ChannelDestroy(g_guestShm.channel);
    g_guestShm.interruptId = -1;
    g_guestShm.connection = -1;
    g_guestShm.channel = -1;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }

  const size_t mapBytes =
      (static_cast<size_t>(g_guestShm.pages) + 1U) * GUEST_SHM_PAGE_SIZE_V50;
  void* controlMap = mmap(nullptr, mapBytes, PROT_READ | PROT_WRITE,
      MAP_SHARED | MAP_PHYS, NOFD,
      static_cast<off_t>(g_guestShm.factory->shmem));
  if (controlMap == MAP_FAILED) {
    std::perror("[SHMEM] mmap(control/data)");
    InterruptDetach(g_guestShm.interruptId);
    ConnectDetach(g_guestShm.connection);
    ChannelDestroy(g_guestShm.channel);
    g_guestShm.interruptId = -1;
    g_guestShm.connection = -1;
    g_guestShm.channel = -1;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }

  g_guestShm.control = static_cast<volatile guest_shm_control*>(controlMap);
  g_guestShm.index = g_guestShm.control->idx;
  g_guestShm.data = reinterpret_cast<volatile char*>(controlMap) +
                    GUEST_SHM_PAGE_SIZE_V50;
  if (g_guestShm.index >= GUEST_SHM_MAX_CLIENTS ||
      (static_cast<size_t>(g_guestShm.index) + 1U) *
          GUEST_SHM_SLOT_BYTES_V50 >
          static_cast<size_t>(g_guestShm.pages) * GUEST_SHM_PAGE_SIZE_V50) {
    std::cerr << "[SHMEM] Invalid client index/slot bounds: index="
              << g_guestShm.index << ", pages=" << g_guestShm.pages
              << std::endl;
    munmap(controlMap, mapBytes);
    g_guestShm.control = nullptr;
    g_guestShm.data = nullptr;
    InterruptDetach(g_guestShm.interruptId);
    ConnectDetach(g_guestShm.connection);
    ChannelDestroy(g_guestShm.channel);
    g_guestShm.interruptId = -1;
    g_guestShm.connection = -1;
    g_guestShm.channel = -1;
    munmap(factoryMap, GUEST_SHM_PAGE_SIZE_V50);
    g_guestShm.factory = nullptr;
    return false;
  }

  g_guestShm.mySlot = g_guestShm.data +
      static_cast<size_t>(g_guestShm.index) * GUEST_SHM_SLOT_BYTES_V50;
  g_guestShm.activeMask = g_guestShm.control->status >> 16U;
  g_guestShm.initialized = true;

  std::cout << "[SHMEM] Attached to region '" << regionName
            << "', client index=" << g_guestShm.index
            << ", pages=" << g_guestShm.pages
            << ", active_mask=0x" << std::hex << g_guestShm.activeMask
            << ", factory=0x" << factoryPaddr
            << ", interrupt=" << std::dec << g_guestShm.interrupt
            << std::endl;
  return true;
}

void* guestShmInterruptThread(void*) {

  if (ThreadCtl(_NTO_TCTL_IO, nullptr) == -1) {
    std::perror("[SHMEM] IRQ thread ThreadCtl(_NTO_TCTL_IO)");
    return nullptr;
  }
  //std::cout << "[SHMEM] Guest interrupt receiver started." << std::endl;
  while (g_running.load()) {
    struct _pulse pulse{};
    const int rc = MsgReceivePulse(g_guestShm.channel, &pulse,
                                   sizeof(pulse), nullptr);
    if (rc == -1) {
      if (errno == EINTR) continue;
      if (!g_running.load()) break;
      std::perror("[SHMEM] MsgReceivePulse");
      break;
    }
    if (pulse.code == PULSE_CODE_SHM_STOP) break;
    if (pulse.code == PULSE_CODE_SHM_IRQ) {
      // Match ghstest.c: read pending sender bits and active-client mask
      // before unmasking the guest shared-memory interrupt.
      const uint32_t status = g_guestShm.control->status;
      const uint32_t pending = status & 0xFFFFU;
      const uint32_t active = status >> 16U;
      __sync_synchronize();

      for (unsigned i = 0; i < GUEST_SHM_MAX_CLIENTS; ++i) {
        if ((pending & (1U << i)) == 0U || i == g_guestShm.index)
          continue;
        const volatile char* slot =
            g_guestShm.data + static_cast<size_t>(i) * GUEST_SHM_SLOT_BYTES;
        char record[GUEST_SHM_SLOT_BYTES + 1U]{};
        size_t n = 0;
        while (n < GUEST_SHM_SLOT_BYTES && slot[n] != '\0') {
          record[n] = slot[n];
          ++n;
        }
        std::cout << "[SHMEM] Host/client " << i
                  << " notified guest; record='" << record << "'"
                  << std::endl;
      }

      if (active != g_guestShm.activeMask) {
        //std::cout << "[SHMEM] Client mask changed 0x" << std::hex
        //          << g_guestShm.activeMask << " -> 0x" << active
        //          << std::dec << std::endl;
        g_guestShm.activeMask = active;
      }
      (void)InterruptUnmask(g_guestShm.interrupt, g_guestShm.interruptId);
    }
  }
  //std::cout << "[SHMEM] Guest interrupt receiver stopped." << std::endl;
  return nullptr;
}


void publishGuestSharedMemoryStatus(const char* token, 
                                    bool online) { 
                                    
  if (!g_guestShm.initialized || !g_guestShm.mySlot) {
     return;
  }
  char message[GUEST_SHM_SLOT_BYTES_V50]{};
  
  const int n = std::snprintf(message, sizeof(message),
      GUEST_SHM_STATUS_PREFIX "%c%s%c%s",
      GUEST_SHM_STATUS_SEPARATOR, token, GUEST_SHM_STATUS_SEPARATOR,
      online ? "ONLINE" : "OFFLINE");
  
  if (n <= 0 || static_cast<size_t>(n) >= sizeof(message)) {
    std::cerr << "[SHMEM] Status record exceeds the client slot size."
              << std::endl;
    return;
  }
  
  for (size_t i = 0; i < GUEST_SHM_SLOT_BYTES_V50; ++i)
    g_guestShm.mySlot[i] = message[i];
  __sync_synchronize();
  g_guestShm.control->notify = ~0;  // ghstest.c: notify every other attached client
}


void cleanupGuestSharedMemory() {

  if (!g_guestShm.initialized && !g_guestShm.factory) return;

  // Match ghstest.c teardown ordering: detach the interrupt first, then
  // notify the hypervisor that this client is detaching from the region.
  if (g_guestShm.interruptId != -1) {
    InterruptDetach(g_guestShm.interruptId);
    g_guestShm.interruptId = -1;
  }

  if (g_guestShm.initialized && g_guestShm.control) {
    g_guestShm.control->detach = 0;
    __sync_synchronize();
    const size_t bytes =
        (static_cast<size_t>(g_guestShm.pages) + 1U) * GUEST_SHM_PAGE_SIZE_V50;
    munmap(const_cast<guest_shm_control*>(g_guestShm.control), bytes);
  }
  if (g_guestShm.connection != -1) ConnectDetach(g_guestShm.connection);
  if (g_guestShm.channel != -1) ChannelDestroy(g_guestShm.channel);
  if (g_guestShm.factory)
    munmap(const_cast<guest_shm_factory*>(g_guestShm.factory),
           GUEST_SHM_PAGE_SIZE_V50);
  g_guestShm = GuestShmContext{};
}

void stopGuestShmInterruptThread() {
  if (g_guestShm.connection != -1)
    (void)MsgSendPulse(g_guestShm.connection, -1, PULSE_CODE_SHM_STOP, 0);
}


void* hostSupervisorSharedMemoryThread(void* arg) {

  const SupervisorClientConfig config = *static_cast<SupervisorClientConfig*>(arg);
  bool lastReported = false;
  bool haveReported = false;
  uint64_t lastReportMs = 0;
  
  std::cout << "[SUPERVISOR] Shared-memory reporting thread started; region "
            << "client index " << g_guestShm.index << std::endl;
  
  while (g_running.load()) {
    const bool appOnline = g_clientConnected.load();
    const uint64_t now = monotonicMs();
    
    if (!haveReported || appOnline != lastReported ||
        now - lastReportMs >= static_cast<uint64_t>(SUPERVISOR_REPORT_PERIOD_MS)) {
      publishGuestSharedMemoryStatus(config.token, appOnline);
      lastReported = appOnline;
      haveReported = true;
      lastReportMs = now;
      //std::cout << "[SUPERVISOR] Digital Cockpit status published through "
      //          << "shared memory: " << (appOnline ? "ONLINE" : "OFFLINE")
      //          << std::endl;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(SUPERVISOR_RECONNECT_MS));
  }
  std::cout << "[SUPERVISOR] Shared-memory reporting thread stopped." << std::endl;
  return nullptr;
}

void* hostSupervisorClientThread(void* arg) {
  
  const SupervisorClientConfig config = *static_cast<SupervisorClientConfig*>(arg);
  if (config.sharedMemory){
    return hostSupervisorSharedMemoryThread(arg);
  }
  
  bool lastReported = false;
  bool haveReported = false;
  uint64_t lastReportMs = 0;
  std::cout << "[SUPERVISOR] TCP reporting thread started; target "
            << config.host << ":" << config.port << std::endl;

  while (g_running.load()) {
  
    const bool appOnline = g_clientConnected.load();
    const uint64_t now = monotonicMs();
  
    if (!haveReported || appOnline != lastReported ||
        now - lastReportMs >= static_cast<uint64_t>(SUPERVISOR_REPORT_PERIOD_MS)) {
      int fd = socket(AF_INET, SOCK_STREAM, 0);
      bool success = false;
      if (fd >= 0) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(static_cast<uint16_t>(config.port));
        if (inet_aton(config.host, &address.sin_addr) != 0 &&
            connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
          char message[384]{};
          const int n = std::snprintf(message, sizeof(message),
              "{\"type\":\"COCKPIT_STATUS\",\"token\":\"%s\",\"status\":\"%s\",\"timestamp_ms\":%llu}\n",
              config.token, appOnline ? "ONLINE" : "OFFLINE",
              static_cast<unsigned long long>(now));
          success = n > 0 && static_cast<size_t>(n) < sizeof(message) &&
                    sendAllTcp(fd, message, static_cast<size_t>(n));
        } 
        else {
          std::perror("[SUPERVISOR] connect");
        }
        close(fd);
      } 
      else {
        std::perror("[SUPERVISOR] socket");
      }
      
      if (success) {
        lastReported = appOnline;
        haveReported = true;
        lastReportMs = now;
        std::cout << "[SUPERVISOR] Digital Cockpit status reported: "
                  << (appOnline ? "ONLINE" : "OFFLINE") << std::endl;
      } 
      else {
        std::cerr << "[SUPERVISOR] Report failed; will retry." << std::endl;
        haveReported = false;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(SUPERVISOR_RECONNECT_MS));
  }
  
  std::cout << "[SUPERVISOR] Reporting thread stopped." << std::endl;
  return nullptr;
}


} // namespace adas
