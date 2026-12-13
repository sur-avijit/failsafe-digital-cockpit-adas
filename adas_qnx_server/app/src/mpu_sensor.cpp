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

// QNX I2C helpers. The shared platform mutex serializes complete transactions
// from this IMU worker against individual VL53L1X platform transfers.
struct MpuI2cMessage {
  i2c_sendrecv_t hdr;
  uint8_t data[14];
};


int mpuRead(uint8_t address, uint8_t reg, uint8_t* data, uint32_t length) {

  if (!data || length == 0 || length > 14U){ 
     return EINVAL;
  }
  
  MpuI2cMessage msg{};
  msg.hdr.slave.addr = address;
  msg.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
  msg.hdr.send_len = 1;
  msg.hdr.recv_len = length;
  msg.hdr.stop = 1;
  msg.data[0] = reg;
  if (VL53L1_QNX_I2C_Lock() != EOK) { 
     return ETIMEDOUT; 
  }
 
  const uint64_t timeoutNs = 250ULL * 1000ULL * 1000ULL;
  if (TimerTimeout(CLOCK_MONOTONIC,
                   _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                   nullptr, 
                   &timeoutNs, 
                   nullptr) == -1) {
                   
    const int timeoutSetupError = errno;
    VL53L1_QNX_I2C_Unlock();
    return timeoutSetupError ? timeoutSetupError : EIO;
  }
  const int rc = devctl(g_mpuFd, DCMD_I2C_SENDRECV, &msg,
                        sizeof(i2c_sendrecv_t) + length, nullptr);
  VL53L1_QNX_I2C_Unlock();
  if (rc == EOK) { 
     std::memcpy(data, msg.data, length);
  }
  
  return rc;
}


int mpuWrite(uint8_t address, 
             uint8_t reg, 
             uint8_t value) {

  MpuI2cMessage msg{};
  msg.hdr.slave.addr = address;
  msg.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
  msg.hdr.send_len = 2;
  msg.hdr.recv_len = 0;
  msg.hdr.stop = 1;
  msg.data[0] = reg;
  msg.data[1] = value;
  if (VL53L1_QNX_I2C_Lock() != EOK) return ETIMEDOUT;
  const uint64_t timeoutNs = 250ULL * 1000ULL * 1000ULL;
  if (TimerTimeout(CLOCK_MONOTONIC,
                   _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                   nullptr, &timeoutNs, nullptr) == -1) {
    const int timeoutSetupError = errno;
    VL53L1_QNX_I2C_Unlock();
    return timeoutSetupError ? timeoutSetupError : EIO;
  }
  const int rc = devctl(g_mpuFd, DCMD_I2C_SENDRECV, &msg,
                        sizeof(i2c_sendrecv_t) + 2, nullptr);
  VL53L1_QNX_I2C_Unlock();
  return rc;
}

int16_t decodeS16BE(const uint8_t* p) {
  return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

void publishMpu(const MpuReading& reading) {

  std::lock_guard<std::mutex> lock(g_mpuMutex);
  g_mpuReading = reading;
}

MpuReading getMpuReading(uint64_t nowMs) {

  std::lock_guard<std::mutex> lock(g_mpuMutex);
  MpuReading r = g_mpuReading;
  if (r.status == 0 &&
      (r.updatedMs == 0 || nowMs - r.updatedMs > MPU_STALE_TIMEOUT_MS))
    r.status = 2;
  return r;
}

void* mpuWorkerThread(void*) {

  std::cout << "[MPU] I2C worker started: /dev/i2c1, address 0x68/0x69."
            << std::endl;
            
  g_mpuFd = open("/dev/i2c1", O_RDWR);
  
  if (g_mpuFd < 0) {
    std::perror("[MPU] open /dev/i2c1");
    MpuReading failed{}; 
    failed.status = 1; 
    publishMpu(failed);
    return nullptr;
  }

  uint8_t address = MPU_ADDR_PRIMARY;
  uint8_t who = 0;
  int rc = mpuRead(address, MPU_REG_WHO_AM_I, &who, 1);
  if (rc != EOK) {
    address = MPU_ADDR_ALTERNATE;
    rc = mpuRead(address, MPU_REG_WHO_AM_I, &who, 1);
  }
  
  if (rc != EOK) {
    std::cerr << "[MPU] No response at 0x68 or 0x69; worker disabled."
              << std::endl;
    MpuReading failed{}; 
    failed.status = 1; 
    publishMpu(failed);
    close(g_mpuFd); 
    g_mpuFd = -1;
    return nullptr;
  }

  std::cout << "[MPU] Responding at 0x" << std::hex
            << static_cast<unsigned>(address) << ", WHO_AM_I=0x"
            << static_cast<unsigned>(who) << std::dec << "." << std::endl;
  if (who == 0x74) {
    std::cout << "[MPU] WHO_AM_I=0x74 observed on this module; exact silicon "
                 "identity is not asserted." << std::endl;
  } 
  else if (who == 0x68) {
    std::cout << "[MPU] WHO_AM_I matches conventional MPU-6050 identity."
              << std::endl;
  } 
  else if (who == 0x70) {
    std::cout << "[MPU] WHO_AM_I matches documented MPU-6500 identity."
              << std::endl;
  } 
  else {
    std::cout << "[MPU] Unrecognized WHO_AM_I; attempting compatible "
                 "register acquisition." << std::endl;
  }

  // Wake the device and explicitly select the validated +/-2g and +/-250dps
  // full-scale ranges. Preserve all other configuration bits.
  if (mpuWrite(address, MPU_REG_PWR_MGMT_1, 0x00) != EOK ||
      mpuWrite(address, 0x1C, 0x00) != EOK ||
      mpuWrite(address, 0x1B, 0x00) != EOK) {
    std::cerr << "[MPU] Initialization write failed." << std::endl;
    MpuReading failed{}; 
    failed.status = 1; 
    failed.whoAmI = who; 
    publishMpu(failed);
    close(g_mpuFd); 
    g_mpuFd = -1;
    return nullptr;
  }
  
  uint8_t accelCfg = 0xff;
  uint8_t gyroCfg = 0xff; 
  uint8_t power = 0xff;
  
  if (mpuRead(address, 0x1C, &accelCfg, 1) != EOK ||
      mpuRead(address, 0x1B, &gyroCfg, 1) != EOK ||
      mpuRead(address, MPU_REG_PWR_MGMT_1, &power, 1) != EOK ||
      (accelCfg & 0x18) != 0 || (gyroCfg & 0x18) != 0 || (power & 0x40) != 0) {
    std::cerr << "[MPU] Configuration readback failed or full-scale setting "
                 "is not +/-2g and +/-250dps." << std::endl;
    MpuReading failed{}; failed.status = 1; failed.whoAmI = who; publishMpu(failed);
    close(g_mpuFd); g_mpuFd = -1;
    return nullptr;
  }
  std::cout << "[MPU] Initialized; verified +/-2g, +/-250 deg/s; sampling "
            << MPU_SAMPLE_PERIOD_MS << " ms." << std::endl;

  double prevAx = 0; 
  double prevAy = 0; 
  double prevAz = 0;
  uint64_t prevMs = 0;
  
  while (g_running.load()) {
  
    uint8_t data[14]{};
    rc = mpuRead(address, MPU_REG_ACCEL_XOUT_H, data, sizeof(data));
    if (rc == EOK) {
      const int16_t rawAx = decodeS16BE(&data[0]);
      const int16_t rawAy = decodeS16BE(&data[2]);
      const int16_t rawAz = decodeS16BE(&data[4]);
      const int16_t rawTemp = decodeS16BE(&data[6]);
      const int16_t rawGx = decodeS16BE(&data[8]);
      const int16_t rawGy = decodeS16BE(&data[10]);
      const int16_t rawGz = decodeS16BE(&data[12]);
      const double ax = (rawAx / 16384.0) * 9.80665;
      const double ay = (rawAy / 16384.0) * 9.80665;
      const double az = (rawAz / 16384.0) * 9.80665;
      const uint64_t now = monotonicMs();
      double jerk = 0.0;
      if (prevMs != 0 && now > prevMs) {
        const double dt = static_cast<double>(now - prevMs) / 1000.0;
        const double dx = (ax - prevAx) / dt;
        const double dy = (ay - prevAy) / dt;
        const double dz = (az - prevAz) / dt;
        jerk = std::sqrt(dx*dx + dy*dy + dz*dz);
      }
      MpuReading reading{};
      reading.ax = ax; reading.ay = ay; reading.az = az;
      reading.gx = rawGx / 131.0;
      reading.gy = rawGy / 131.0;
      reading.gz = rawGz / 131.0;
      reading.temperatureC = (rawTemp / 333.87) + 21.0;
      reading.jerk = jerk;
      reading.status = 0; 
      reading.whoAmI = who; 
      reading.updatedMs = now;
      publishMpu(reading);
      prevAx = ax; 
      prevAy = ay; 
      prevAz = az; 
      prevMs = now;
    } 
    else {
      MpuReading failed{}; 
      failed.status = 1; 
      failed.whoAmI = who;
      publishMpu(failed);
      std::cerr << "[MPU] 14-byte sample read failed: " << rc << std::endl;
    }
    usleep(static_cast<useconds_t>(MPU_SAMPLE_PERIOD_MS * 1000));
  }

  close(g_mpuFd); 
  g_mpuFd = -1;
  MpuReading stopped{}; 
  stopped.status = 3; 
  stopped.whoAmI = who;
  publishMpu(stopped);
  std::cout << "[MPU] I2C worker stopped." << std::endl;
  return nullptr;
}


} // namespace adas
