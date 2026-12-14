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

/* 
* Standalone VL53L1X continuous-ranging test for QNX SDP 8.0. 
*/

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "vl53l1_api.h"
#include "vl53l1_platform_init.h"

#define SENSOR_I2C_ADDRESS 0x29U
#define I2C_SPEED_KHZ      400U
#define TIMING_BUDGET_US   50000U
#define INTER_MEASUREMENT_MS 100U

static volatile sig_atomic_t g_running = 1;
static void on_signal(int sig) { 
   (void)sig; 
   g_running = 0; 
}

static int check_api(const char *step, VL53L1_Error status)
{
    if (status == VL53L1_ERROR_NONE) return 0;
    fprintf(stderr, "ERROR: %s failed: VL53L1_Error=%d\n", step, (int)status);
    return -1;
}


int main(void)
{
    VL53L1_Dev_t device;
    VL53L1_RangingMeasurementData_t measurement;
    VL53L1_Error status;
    unsigned long sample = 0;
    int initialized = 0;

    memset(&device, 0, sizeof(device));
    memset(&measurement, 0, sizeof(measurement));
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    printf("QNX VL53L1X standalone ranging test\n");
    printf("I2C: /dev/i2c1, address 0x%02X, %u kHz\n",
           SENSOR_I2C_ADDRESS, I2C_SPEED_KHZ);

    status = VL53L1_platform_init(&device, SENSOR_I2C_ADDRESS,
                                  VL53L1_I2C, I2C_SPEED_KHZ);
                                  
    if (check_api("platform init / I2C open", status) != 0) {
       goto cleanup;
    }
    
    initialized = 1;

    status = VL53L1_DataInit(&device);
    if (check_api("VL53L1_DataInit", status) != 0) goto cleanup;
    printf("DataInit: PASS\n");

    status = VL53L1_StaticInit(&device);
    if (check_api("VL53L1_StaticInit", status) != 0) goto cleanup;
    printf("StaticInit: PASS\n");

    status = VL53L1_SetDistanceMode(&device, VL53L1_DISTANCEMODE_LONG);
    if (check_api("SetDistanceMode(LONG)", status) != 0) goto cleanup;

    status = VL53L1_SetMeasurementTimingBudgetMicroSeconds(
        &device, TIMING_BUDGET_US);
    if (check_api("SetMeasurementTimingBudget", status) != 0) goto cleanup;

    status = VL53L1_SetInterMeasurementPeriodMilliSeconds(
        &device, INTER_MEASUREMENT_MS);
    if (check_api("SetInterMeasurementPeriod", status) != 0) goto cleanup;

    status = VL53L1_StartMeasurement(&device);
    if (check_api("StartMeasurement", status) != 0) goto cleanup;

    printf("Continuous ranging started (LONG, budget=%u us, period=%u ms).\n",
           TIMING_BUDGET_US, INTER_MEASUREMENT_MS);
    printf("Move a target in front of the sensor. Press Ctrl-C to stop.\n\n");

    while (g_running) {
    
        uint8_t ready = 0;
        status = VL53L1_GetMeasurementDataReady(&device, &ready);
        
        if (status != VL53L1_ERROR_NONE) {
            fprintf(stderr, "GetMeasurementDataReady failed: %d\n", (int)status);
            usleep(10000);
            continue;
        }
        if (!ready) {
            usleep(5000);
            continue;
        }

        status = VL53L1_GetRangingMeasurementData(&device, &measurement);
        if (status != VL53L1_ERROR_NONE) {
            fprintf(stderr, "GetRangingMeasurementData failed: %d\n", (int)status);
        } 
        else {
            char range_status[VL53L1_MAX_STRING_LENGTH];
            memset(range_status, 0, sizeof(range_status));
            (void)VL53L1_GetRangeStatusString(measurement.RangeStatus,
                                             range_status);
            ++sample;
            printf("%lu: distance=%d mm, rangeStatus=%u (%s), "
                   "signal=%.3f MCPS, ambient=%.3f MCPS\n",
                   sample, measurement.RangeMilliMeter,
                   measurement.RangeStatus,
                   range_status[0] ? range_status : "status text unavailable",
                   (double)measurement.SignalRateRtnMegaCps / 65536.0,
                   (double)measurement.AmbientRateRtnMegaCps / 65536.0);
            fflush(stdout);
        }

        status = VL53L1_ClearInterruptAndStartMeasurement(&device);
        if (status != VL53L1_ERROR_NONE) {
            fprintf(stderr, "ClearInterruptAndStartMeasurement failed: %d\n",
                    (int)status);
            usleep(50000);
        }
    }

    (void)VL53L1_StopMeasurement(&device);
    printf("\nRanging stopped. Samples=%lu\n", sample);

cleanup:
    if (initialized) {
        VL53L1_Error term = VL53L1_platform_terminate(&device);
        if (term != VL53L1_ERROR_NONE)
            fprintf(stderr, "Platform terminate returned %d\n", (int)term);
    }
    
    return (status == VL53L1_ERROR_NONE) ? 0 : 1;
}
