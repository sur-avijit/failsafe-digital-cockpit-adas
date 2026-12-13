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

Vl53Reading getVl53Reading(uint64_t nowMs) {

  std::lock_guard<std::mutex> lock(g_vl53Mutex);
  Vl53Reading reading = g_vl53Reading;
  
  if (reading.status == 0 && (reading.updatedMs == 0 ||
       nowMs - reading.updatedMs > VL53L1X_STALE_TIMEOUT_MS))
    reading.status = 2;
  return reading;
}

void publishVl53Status(uint8_t status, 
                       uint8_t rangeStatus,
                       double distanceCm, 
                       double signalMcps,
                       double ambientMcps) {
                       
  std::lock_guard<std::mutex> lock(g_vl53Mutex);
  g_vl53Reading.status = status;
  g_vl53Reading.rangeStatus = rangeStatus;
  g_vl53Reading.distanceCm = distanceCm;
  g_vl53Reading.signalMcps = signalMcps;
  g_vl53Reading.ambientMcps = ambientMcps;
  g_vl53Reading.updatedMs = monotonicMs();
}


void* vl53l1xWorkerThread(void*) {

  std::cout << "[VL53L1X] I2C worker started: /dev/i2c1, address 0x29."
            << std::endl;
  
  while (g_running.load()) {
    VL53L1_Dev_t device{};
    bool platformOpen = false;
    bool measurementStarted = false;
    
    VL53L1_Error rc = VL53L1_platform_init( &device, 
                                            static_cast<uint8_t>(VL53L1X_I2C_ADDRESS),
                                            VL53L1_I2C, 
                                            VL53L1X_I2C_SPEED_KHZ);
    if (rc == VL53L1_ERROR_NONE) {
      platformOpen = true;
      rc = VL53L1_DataInit(&device);
    }
    
    if (rc == VL53L1_ERROR_NONE) rc = VL53L1_StaticInit(&device);
    
    if (rc == VL53L1_ERROR_NONE)
      rc = VL53L1_SetDistanceMode(&device, VL53L1_DISTANCEMODE_LONG);
    
    if (rc == VL53L1_ERROR_NONE)
      rc = VL53L1_SetMeasurementTimingBudgetMicroSeconds(
          &device, VL53L1X_TIMING_BUDGET_US);
    
    if (rc == VL53L1_ERROR_NONE)
      rc = VL53L1_SetInterMeasurementPeriodMilliSeconds(
          &device, VL53L1X_INTER_MEASUREMENT_MS);
    if (rc == VL53L1_ERROR_NONE) {
      rc = VL53L1_StartMeasurement(&device);
      measurementStarted = (rc == VL53L1_ERROR_NONE);
    }

    if (rc != VL53L1_ERROR_NONE) {
      std::cerr << "[VL53L1X] Initialization/start failed: "
                << static_cast<int>(rc) << std::endl;
      publishVl53Status(1, 255, 0.0, 0.0, 0.0);
    } 
    else {
      std::cout << "[VL53L1X] Continuous ranging active (LONG, "
                << VL53L1X_TIMING_BUDGET_US << " us budget, "
                << VL53L1X_INTER_MEASUREMENT_MS << " ms period)."
                << std::endl;
                
      while (g_running.load()) {
        uint8_t ready = 0;
        rc = VL53L1_GetMeasurementDataReady(&device, &ready);
        if (rc != VL53L1_ERROR_NONE) {
          std::cerr << "[VL53L1X] GetMeasurementDataReady failed: "
                    << static_cast<int>(rc) << std::endl;
          publishVl53Status(1, 255, 0.0, 0.0, 0.0);
          break;
        }
        if (!ready) { usleep(5000); continue; }

        VL53L1_RangingMeasurementData_t measurement{};
        rc = VL53L1_GetRangingMeasurementData(&device, &measurement);
        if (rc != VL53L1_ERROR_NONE) {
          std::cerr << "[VL53L1X] Measurement read failed: "
                    << static_cast<int>(rc) << std::endl;
          publishVl53Status(1, 255, 0.0, 0.0, 0.0);
          break;
        }

        const double signal = static_cast<double>(measurement.SignalRateRtnMegaCps) / 65536.0;
        const double ambient = static_cast<double>(measurement.AmbientRateRtnMegaCps) / 65536.0;
        if (measurement.RangeStatus == 0) {
          publishVl53Status(0, measurement.RangeStatus,
              static_cast<double>(measurement.RangeMilliMeter) / 10.0,
              signal, ambient);
        } 
        else {
          // Invalid ST range status: never reuse a previous valid distance.
          publishVl53Status(1, measurement.RangeStatus, 0.0, signal, ambient);
        }

        rc = VL53L1_ClearInterruptAndStartMeasurement(&device);
        if (rc != VL53L1_ERROR_NONE) {
          std::cerr << "[VL53L1X] Clear/start failed: "
                    << static_cast<int>(rc) << std::endl;
          publishVl53Status(1, 255, 0.0, 0.0, 0.0);
          break;
        }
      }
    }

    if (measurementStarted) (void)VL53L1_StopMeasurement(&device);
    if (platformOpen) (void)VL53L1_platform_terminate(&device);
    if (g_running.load()) {
      const uint64_t retryStart = monotonicMs();
      while (g_running.load() &&
             monotonicMs() - retryStart < VL53L1X_RETRY_DELAY_MS)
        usleep(50000);
    }
  }
  publishVl53Status(3, 255, 0.0, 0.0, 0.0);
  std::cout << "[VL53L1X] I2C worker stopped." << std::endl;
  
  return nullptr;
}


} // namespace adas
