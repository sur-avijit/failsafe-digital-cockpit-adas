/*
 * ADAS QNX Server v1.1
 * Copyright 2026 Avijit Sur
 * SPDX-License-Identifier: Apache-2.0
 *
 * Shared declarations for the modular QNX ADAS server.
 */
 
#ifndef ADAS_QNX_SERVER_HPP
#define ADAS_QNX_SERVER_HPP

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <sys/neutrino.h>
#include <sys/iomgr.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/neutrino.h>
#include <fcntl.h>
#include <devctl.h>
#include <hw/i2c.h>
#include <sys/mman.h>
#include "guest_shm.h"
#include <sys/syspage.h>
#include <hw/inout.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <condition_variable>
#include <chrono>
#include <iostream>
#include <fstream>
#include <map>
#include <sstream>
#include <cctype>
#include <mutex>
#include <thread>
#include <string>

#include <map>
#include <vector>

#define VL53L1DevDataGet(Dev, field) (Dev->Data.field)
#define VL53L1DevDataSet(Dev, field, data) ((Dev->Data.field) = (data))

#define GUEST_SHM_PAGE_SIZE             0x1000U
#define GUEST_SHM_SLOT_BYTES               256U
#define GUEST_SHM_PULSE_CODE_NOTIFY           0
#define GUEST_SHM_STATUS_PREFIX      "COCKPIT_STATUS"
#define GUEST_SHM_STATUS_SEPARATOR   '|'

extern "C" {
 int VL53L1_QNX_I2C_Lock(void);
 void VL53L1_QNX_I2C_Unlock(void);
 #include "vl53l1_api.h"
 #include "vl53l1_platform_init.h"
}

namespace adas {

// Application-wide GPIO and decision thresholds used by multiple modules.
constexpr unsigned PIN_TRIG = 17;
constexpr double WARNING_DISTANCE_CM = 50.0;
constexpr double CRITICAL_DISTANCE_CM = 30.0;
constexpr double JERK_EVENT_THRESHOLD = 4.0;  // SIMULATED motion only

// HC-SR04 measurement types are shared by the GPIO driver and sensor pipeline.
enum class HcMeasureStatus { OK, STUCK_HIGH, NO_RISE, PULSE_TIMEOUT, OUT_OF_RANGE };
struct HcMeasurement {
  HcMeasureStatus status;
  double distanceCm;
  double echoUs;
};

HcMeasurement measureHcSr04();
uint8_t hcStatusCode(HcMeasureStatus status);

constexpr size_t GUEST_SHM_PAGE_SIZE_V50 = GUEST_SHM_PAGE_SIZE;
constexpr size_t GUEST_SHM_SLOT_BYTES_V50 = GUEST_SHM_SLOT_BYTES;
static_assert(sizeof(guest_shm_factory) == 64, "guest_shm_factory ABI layout mismatch");
static_assert(sizeof(guest_shm_control) == 16, "guest_shm_control ABI layout mismatch");
static_assert(GUEST_SHM_MAX_CLIENTS == 16U, "shared-memory client count differs from the QNX ABI");

constexpr int PULSE_CODE_SENSOR_TIMER = _PULSE_CODE_MINAVAIL + 0;
constexpr int PULSE_CODE_WATCHDOG_TIMER = _PULSE_CODE_MINAVAIL + 1;
constexpr int PULSE_CODE_STOP = _PULSE_CODE_MINAVAIL + 2;
constexpr uint16_t MSG_TYPE_ADAS_DATA = 0x100;
constexpr int SENSOR_PERIOD_MS = 80;
constexpr uint32_t VL53L1X_I2C_ADDRESS = 0x29U;
constexpr uint16_t VL53L1X_I2C_SPEED_KHZ = 400U;
constexpr uint32_t VL53L1X_TIMING_BUDGET_US = 50000U;
constexpr uint32_t VL53L1X_INTER_MEASUREMENT_MS = 100U;
constexpr uint64_t VL53L1X_STALE_TIMEOUT_MS = 500U;
constexpr uint64_t VL53L1X_RETRY_DELAY_MS = 2000U;
constexpr int WATCHDOG_PERIOD_MS = 500;
constexpr uint64_t AGL_BOOT_GRACE_MS = 15000;
constexpr int TCP_POLL_TIMEOUT_MS = 100;
constexpr int TCP_SEND_TIMEOUT_MS = 250;
constexpr int SUPERVISOR_RECONNECT_MS = 2000;
constexpr int SUPERVISOR_REPORT_PERIOD_MS = 5000;
constexpr int PULSE_CODE_SHM_IRQ = GUEST_SHM_PULSE_CODE_NOTIFY;
constexpr int PULSE_CODE_SHM_STOP = _PULSE_CODE_MINAVAIL + 4;
constexpr bool ENABLE_HEARTBEAT_MONITOR = false;
constexpr bool ENABLE_HOST_VM_RESTART = false;
constexpr uint8_t MPU_ADDR_PRIMARY = 0x68;
constexpr uint8_t MPU_ADDR_ALTERNATE = 0x69;
constexpr uint8_t MPU_REG_ACCEL_XOUT_H = 0x3B;
constexpr uint8_t MPU_REG_PWR_MGMT_1 = 0x6B;
constexpr uint8_t MPU_REG_WHO_AM_I = 0x75;
constexpr uint64_t MPU_STALE_TIMEOUT_MS = 500;
constexpr uint64_t MPU_SAMPLE_PERIOD_MS = 100;
constexpr int DEFAULT_TCP_PORT = 5000;
constexpr const char* DEFAULT_SUPERVISOR_HOST = "192.168.1.5";
constexpr int DEFAULT_SUPERVISOR_PORT = 46002;
constexpr uintptr_t DEFAULT_SHM_FACTORY_PADDR = 0x1c050000ULL;
constexpr int DEFAULT_SHM_INTERRUPT = 38;

struct AdasSnapshot {
  uint64_t sequence;
  uint8_t severity;
  double hcSr04DistanceCm;
  uint8_t hcSr04Status;
  double vl53l1xDistanceCm;
  uint8_t vl53l1xStatus;
  uint8_t vl53l1xRangeStatus;
  double vl53l1xSignalMcps;
  double vl53l1xAmbientMcps;
  double fusedDistanceCm;
  uint8_t distanceFusionStatus;
  double accelerationX, accelerationY, accelerationZ;
  double angularRateX, angularRateY, angularRateZ;
  double jerkMagnitude;
  double temperatureC;
  uint8_t mpuCompatibleStatus;
  uint8_t mpuWhoAmI;
  uint8_t motionEvent;
  uint8_t greenLed, blueLed, redLed;
  uint8_t qnxStatus;
  char latestEvent[96];
};

struct AdasIpcMessage {
  uint16_t type;
  uint16_t payloadLen;
  AdasSnapshot snapshot;
};

union ReceiveBuffer {
  struct _pulse pulse;
  AdasIpcMessage msg;
};

struct Vl53Reading {
  double distanceCm = 0.0;
  double signalMcps = 0.0;
  double ambientMcps = 0.0;
  uint8_t status = 3;
  uint8_t rangeStatus = 255;
  uint64_t updatedMs = 0;
};

struct MpuReading {
  double ax = 0.0, ay = 0.0, az = 0.0;
  double gx = 0.0, gy = 0.0, gz = 0.0;
  double temperatureC = 0.0;
  double jerk = 0.0;
  uint8_t status = 3;
  uint8_t whoAmI = 0;
  uint64_t updatedMs = 0;
};

struct GuestShmContext {
  volatile guest_shm_factory* factory = nullptr;
  volatile guest_shm_control* control = nullptr;
  volatile char* data = nullptr;
  volatile char* mySlot = nullptr;
  int channel = -1;
  int connection = -1;
  int interruptId = -1;
  int interrupt = -1;
  unsigned index = 0;
  unsigned pages = 0;
  unsigned activeMask = 0;
  bool initialized = false;
};

struct SupervisorClientConfig {
  char host[64];
  int port;
  char token[128];
  bool sharedMemory;
};

// Process-wide state. Definitions are centralized in state.cpp.
extern GuestShmContext g_guestShm;
extern int g_sensorChid, g_sensorCoid, g_ipcChid, g_ipcCoid;
extern int g_watchdogChid, g_watchdogCoid;
extern std::atomic<bool> g_running, g_clientConnected, g_aglEverConnected;
extern std::atomic<uint64_t> g_lastAglActivityMs;
extern std::mutex g_snapshotMutex;
extern std::condition_variable g_snapshotChanged;
extern AdasSnapshot g_latestSnapshot;
extern uint64_t g_snapshotGeneration;
extern bool g_haveSnapshot;
extern std::mutex g_vl53Mutex;
extern Vl53Reading g_vl53Reading;
extern std::mutex g_mpuMutex;
extern MpuReading g_mpuReading;
extern uintptr_t g_gpioBase;
extern uint64_t g_cyclesPerSecond;
extern int g_mpuFd;

// Shared utilities and module entry points.
uint64_t monotonicMs();
bool initializeGpio();
void setGpioLevel(unsigned pin, bool high);
void setLeds(bool green, bool blue, bool red);
void* mpuWorkerThread(void*);
void* vl53l1xWorkerThread(void*);
MpuReading getMpuReading(uint64_t nowMs);
Vl53Reading getVl53Reading(uint64_t nowMs);
void publishVl53Status(uint8_t status, uint8_t rangeStatus,
                       double distanceCm, double signalMcps,
                       double ambientMcps);
void* sensorProducerThread(void*);
void* ipcReceiverThread(void*);
bool serializeSnapshot(const AdasSnapshot&, char*, size_t, size_t*);
bool sendAllTcp(int fd, const char* data, size_t length);
void* tcpPublisherThread(void*);
bool initializeGuestSharedMemory(const char*, uintptr_t, int);
void* guestShmInterruptThread(void*);
void publishGuestSharedMemoryStatus(const char*, bool);
void cleanupGuestSharedMemory();
void stopGuestShmInterruptThread();
void* hostSupervisorClientThread(void*);
void* bootWatchdogThread(void*);
int createListeningSocket(int port);
int createQnxChannel(int* chid, int* coid, const char* name);
int createRealtimeThread(pthread_t*, void* (*)(void*), void*, int, const char*);
void cleanupChannels();
bool loadAdasServerConfig(const char*, int&, char*, size_t, int&, char*, size_t,
                          std::string&, std::string&, uintptr_t&, int&);
void printUsage(const char*);

} // namespace adas
#endif
