#!/bin/sh
#
# Copyright 2026 Avijit Sur
#
# SPDX-License-Identifier: Apache-2.0
#
# Licensed under the Apache License, Version 2.0.
# You may not use this file except in compliance with the License.
# You may obtain a copy of the License at:
#
# http://www.apache.org/licenses/LICENSE-2.0
#

# Configure Raspberry Pi 5 I2C1 on GPIO2/GPIO3 and verify the attached devices.
# Run as root on the QNX guest.
#
# The driver is a persistent resource-manager process. This script deliberately
# reuses an existing driver instance and never starts a second instance.
#
# Please check QNX documentation here
# https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp_raspberrypi.bcm2712.rpi5_8.0/topic/i2c-dwc-rpi5.html
#


DRIVER_NAME="i2c-dwc-rpi5"
I2C_DEVICE="/dev/i2c1"
LOCK_DIR="/tmp/setup_i2c_port.lock"
DRIVER_STARTUP_TIMEOUT="5"
DRIVER_WAIT_POLL_MS="100"
I2C_TRANSACTION_TIMEOUT="5"

fail()
{
    echo "ERROR: $*" >&2
    exit 1
}

require_command()
{
    command -v "$1" >/dev/null 2>&1 || fail "Required command not found: $1"
}

# Run this hardware setup as root.
if [ "$(id -u)" != "0" ]; then
    fail "Run this script as root on the QNX guest."
fi

require_command gpio-rp1
require_command on
require_command waitfor
require_command slay
require_command isendrecv
require_command timeout

# Prevent two copies of this script from racing and starting the driver twice.
# mkdir is atomic on the target filesystem.
if ! mkdir "$LOCK_DIR" 2>/dev/null; then
    fail "Another setup_i2c_port.sh invocation may already be running (lock: $LOCK_DIR). Check it before removing the lock."
fi
trap 'rmdir "$LOCK_DIR" 2>/dev/null' 0
trap 'exit 1' HUP INT TERM

# Configure the I2C pin mux. Reapplying the same pin configuration is safe.
echo "Configuring GPIO2 as alternate function 3 (I2C1), pull-up enabled"
gpio-rp1 set 2 a3 pu || fail "Could not configure GPIO2"

echo "Configuring GPIO3 as alternate function 3 (I2C1), pull-up enabled"
gpio-rp1 set 3 a3 pu || fail "Could not configure GPIO3"

# First check the device node. If it is already registered, reuse it.
if [ -e "$I2C_DEVICE" ]; then
    echo "$I2C_DEVICE already exists; reusing the existing I2C driver."
else
    # Checking the process table. The driver might be starting or stuck before it has registered /dev/i2c1. 
    # Lets not launch another copy in that case.
    driver_pids=$(slay -p -m name "$DRIVER_NAME" 2>/dev/null || true)

    if [ -n "$driver_pids" ]; then
        echo "$DRIVER_NAME is already running (PID: $driver_pids), but $I2C_DEVICE is not present."
        echo "Waiting up to ${DRIVER_STARTUP_TIMEOUT}s for the existing instance to register the device..."
        waitfor "$I2C_DEVICE" "$DRIVER_STARTUP_TIMEOUT" "$DRIVER_WAIT_POLL_MS" \
            || fail "An existing $DRIVER_NAME process is running, but $I2C_DEVICE did not appear. No second driver instance was started. Inspect the existing process before taking further action."
        echo "$I2C_DEVICE is now available; reusing the existing driver."
    else
        echo "No existing $DRIVER_NAME process or $I2C_DEVICE node found. Starting I2C1 driver..."
        on -d "$DRIVER_NAME" -p0x1f00074000 -c200000000 -q39 --u1 \
            || fail "Could not launch $DRIVER_NAME"

        # Wait AFTER starting the background driver. Do not use 'on -w' here:
        # QNX 'on -w' waits for a device before running its command.
        waitfor "$I2C_DEVICE" "$DRIVER_STARTUP_TIMEOUT" "$DRIVER_WAIT_POLL_MS" \
            || fail "$DRIVER_NAME was launched, but $I2C_DEVICE did not appear within ${DRIVER_STARTUP_TIMEOUT}s. The script will not launch another instance on a subsequent run while the process remains present."

        echo "$DRIVER_NAME started successfully; $I2C_DEVICE is available."
    fi
fi

# Probe the connected devs. The driver remains running after this script 
# exits; a failed probe does not cause the shared I2C driver to be killed.
echo "Checking MPU6050 at I2C address 0x68 (WHO_AM_I register 0x75)..."
if ! timeout -k 1 "$I2C_TRANSACTION_TIMEOUT" \
    isendrecv -n "$I2C_DEVICE" -a 0x68 -l 1 0x75; then
    fail "MPU6050 I2C transaction failed or exceeded ${I2C_TRANSACTION_TIMEOUT}s. The I2C driver is left running for diagnosis."
fi

echo "Checking VL53L1X at I2C address 0x29 (register 0x010F)..."
if ! timeout -k 1 "$I2C_TRANSACTION_TIMEOUT" \
    isendrecv -n "$I2C_DEVICE" -a 0x29 -l 1 0x01 0x0F; then
    fail "VL53L1X I2C transaction failed or exceeded ${I2C_TRANSACTION_TIMEOUT}s. The I2C driver is left running for diagnosis."
fi

echo "I2C1 setup and device checking completed successfully."
exit 0
