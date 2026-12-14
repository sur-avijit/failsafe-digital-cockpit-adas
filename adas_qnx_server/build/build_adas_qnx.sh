#!/bin/sh
set -eu

# Build ADAS QNX Server

QCC=${QCC:-qcc}
QXX=${QXX:-q++}
QNX_VARIANT=${QNX_VARIANT:-gcc_ntoaarch64le}

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)
cd "$ROOT"

# The VL53L1X core and QNX platform adapter are maintained alongside the
# application source tree. Check your BSP_SHMEM_DIR and update accordingly
VL53_ROOT=${VL53_ROOT:-$ROOT}
#BSP_SHMEM_DIR=${BSP_SHMEM_DIR:-/media/avijit/1AF632C0F6329C47/QNX_SDP8.0/bsp/BSP_hyp-guest-arm_be-800_SVN1018940_JBN323/src/apps/hypervisor/demos/shmem-guest}

BSP_SHMEM_DIR="${BSP_SHMEM_DIR:-${QNX_SDP_DIR}/bsp/BSP_hyp-guest-arm_be-800_SVN1018940_JBN323/src/apps/hypervisor/demos/shmem-guest}"

BUILD_DIR="$ROOT/build/adas_qnx"
OBJ_DIR="$BUILD_DIR/obj"
mkdir -p "$OBJ_DIR"

CFLAGS="-V$QNX_VARIANT -D_QNX_SOURCE -std=gnu11 -O2 -Wall -Wextra -I$VL53_ROOT/core/inc -I$VL53_ROOT/platform/inc"
CXXFLAGS="-V$QNX_VARIANT -D_QNX_SOURCE -std=c++17 -O2 -Wall -Wextra -I$ROOT/app/include -I$VL53_ROOT/core/inc -I$VL53_ROOT/platform/inc -I$BSP_SHMEM_DIR"

# Use the QNX adapter and do not compile ST's stock platform.c.
VL53L1X_SOURCES="
platform/vl53l1_platform_qnx.c
platform/src/vl53l1_platform_init.c
platform/src/vl53l1_platform_log.c
core/src/vl53l1_api.c
core/src/vl53l1_api_calibration.c
core/src/vl53l1_api_core.c
core/src/vl53l1_api_debug.c
core/src/vl53l1_api_preset_modes.c
core/src/vl53l1_api_strings.c
core/src/vl53l1_core.c
core/src/vl53l1_core_support.c
core/src/vl53l1_error_strings.c
core/src/vl53l1_register_funcs.c
core/src/vl53l1_silicon_core.c
core/src/vl53l1_wait.c
"

OBJECTS=""
for source in $VL53L1X_SOURCES; do
    source_path="$VL53_ROOT/$source"
    if [ ! -f "$source_path" ]; then
        echo "ERROR: required VL53L1X source not found: $source_path" >&2
        echo "Set VL53_ROOT to the directory containing core/ and platform/." >&2
        exit 1
    fi

    object="$OBJ_DIR/$(basename "${source%.c}").o"
    echo "[CC] $source"
    "$QCC" $CFLAGS -c "$source_path" -o "$object"
    OBJECTS="$OBJECTS $object"
done

if [ ! -f "$BSP_SHMEM_DIR/guest_shm.h" ]; then
    echo "ERROR: guest_shm.h not found under BSP_SHMEM_DIR: $BSP_SHMEM_DIR" >&2
    echo "Set BSP_SHMEM_DIR to the directory containing guest_shm.h." >&2
    exit 1
fi

echo "[CXX] ADAS QNX Server v1.1"
"$QXX" $CXXFLAGS \
    app/src/main.cpp \
    app/src/state.cpp \
    app/src/telemetry.cpp \
    app/src/gpio_hcsr04.cpp \
    app/src/mpu_sensor.cpp \
    app/src/vl53l1x_sensor.cpp \
    app/src/sensor_pipeline.cpp \
    app/src/tcp_publisher.cpp \
    app/src/supervisor_client.cpp \
    app/src/runtime.cpp \
    app/src/config.cpp \
    $OBJECTS \
    -lsocket -lm \
    -o "$ROOT/adas_qnx_server"

echo "Built: $ROOT/adas_qnx_server"
