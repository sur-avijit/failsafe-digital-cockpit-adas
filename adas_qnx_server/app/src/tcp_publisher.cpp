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


bool sendAllTcp(int fd, 
                const char* data, 
                size_t length) {
 
  size_t offset = 0;
  while (offset < length && g_running.load()) {
    const ssize_t n = send(fd, data + offset, length - offset,
                           MSG_NOSIGNAL | MSG_DONTWAIT);
    if (n > 0) {
      offset += static_cast<size_t>(n);
      continue;
    }
    if (n == 0) return false;
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
      struct pollfd pfd{};
      pfd.fd = fd;
      pfd.events = POLLOUT;
      const int prc = poll(&pfd, 1, TCP_SEND_TIMEOUT_MS);
      if (prc > 0 && (pfd.revents & POLLOUT)) continue;
      return false;
    }
    return false;
  }
  return offset == length;
}


void markClientDisconnected(int& clientFd) {

  if (clientFd >= 0) { 
     close(clientFd);
  }
  clientFd = -1;
  g_clientConnected.store(false);
  std::cout << "[TCP] AGL client disconnected." << std::endl;
}


void* tcpPublisherThread(void* arg) {

  const int serverFd = *static_cast<int*>(arg);
  int clientFd = -1;
  uint64_t lastGenerationSent = 0;
  char jsonBuffer[1024]{};

  std::cout << "[TCP] Publisher thread started." << std::endl;

  while (g_running.load()) {
  
    if (clientFd < 0) {
      struct pollfd listenPoll{};
      listenPoll.fd = serverFd;
      listenPoll.events = POLLIN;
      const int prc = poll(&listenPoll, 1, TCP_POLL_TIMEOUT_MS);
      if (prc < 0) {
        if (errno == EINTR) { continue; }
        std::perror("[TCP] poll(listen)");
        break;
      }
      if (prc == 0) continue;
      if (!(listenPoll.revents & POLLIN)) { continue; }

      sockaddr_in clientAddress{};
      socklen_t addressLength = sizeof(clientAddress);
      clientFd = accept(serverFd,
                        reinterpret_cast<sockaddr*>(&clientAddress),
                        &addressLength);
      if (clientFd < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK){
           continue;
        }
        if (g_running.load()) { 
           std::perror("[TCP] accept"); 
        }
        continue;
      }

      const int one = 1;
      if (setsockopt(clientFd, IPPROTO_TCP, TCP_NODELAY, &one,
                     sizeof(one)) == -1) {
        std::perror("[TCP] setsockopt(TCP_NODELAY)");
      }

      char clientIp[INET_ADDRSTRLEN]{};
      if (inet_ntop(AF_INET, &clientAddress.sin_addr, clientIp,
                    sizeof(clientIp)) != nullptr) {
        std::cout << "[TCP] AGL client connected: " << clientIp << std::endl;
      } 
      else {
        std::cout << "[TCP] AGL client connected." << std::endl;
      }
      g_clientConnected.store(true);
      g_aglEverConnected.store(true);
      g_lastAglActivityMs.store(monotonicMs());
      lastGenerationSent = 0;  // Send the latest snapshot immediately.
    }

    // Check for peer close/error and discard inbound bytes. Heartbeat parsing
    // is intentionally disabled because the current Flutter client is RX-only.
    struct pollfd clientPoll{};
    clientPoll.fd = clientFd;
    clientPoll.events = POLLIN;
    const int clientPollRc = poll(&clientPoll, 1, 0);
    if (clientPollRc > 0) {
      if (clientPoll.revents & (POLLERR | POLLHUP | POLLNVAL)) {
        markClientDisconnected(clientFd);
        continue;
      }
      if (clientPoll.revents & POLLIN) {
        char discard[128];
        const ssize_t rx = recv(clientFd, discard, sizeof(discard), MSG_DONTWAIT);
        if (rx == 0) {
          markClientDisconnected(clientFd);
          continue;
        }
        // Positive inbound data is ignored; no heartbeat is inferred from it.
      }
    }

    AdasSnapshot snapshot{};
    uint64_t generation = 0;
    bool haveNewSnapshot = false;
    {
      std::unique_lock<std::mutex> lock(g_snapshotMutex);
      g_snapshotChanged.wait_for(
          lock, std::chrono::milliseconds(50), [&] {
            return !g_running.load() ||
                   (g_haveSnapshot && g_snapshotGeneration != lastGenerationSent);
          });
      if (!g_running.load()) { break; }
      if (g_haveSnapshot && g_snapshotGeneration != lastGenerationSent) {
        snapshot = g_latestSnapshot;
        generation = g_snapshotGeneration;
        haveNewSnapshot = true;
      }
    }

    if (haveNewSnapshot) {
      size_t jsonLength = 0;
      if (!serializeSnapshot(snapshot, jsonBuffer, sizeof(jsonBuffer),
                             &jsonLength)) {
        std::cerr << "[TCP] Failed to serialize ADAS snapshot." << std::endl;
        continue;
      }
      if (!sendAllTcp(clientFd, jsonBuffer, jsonLength)) {
        markClientDisconnected(clientFd);
        continue;
      }
      lastGenerationSent = generation;
    }
  }

  if (clientFd >= 0) {
     close(clientFd);
  }
  g_clientConnected.store(false);
  std::cout << "[TCP] Publisher thread stopped." << std::endl;
  
  return nullptr;
}


} // namespace adas
