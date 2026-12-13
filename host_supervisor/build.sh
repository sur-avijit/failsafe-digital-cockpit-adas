#!/bin/sh
set -eu

: "${QNX_HOST:?Source the QNX SDP environment first}"
: "${QNX_TARGET:?QNX_TARGET is not set}"

CXX="${QNX_CXX:-q++}"
VARIANT="${QNX_VARIANT:-gcc_ntoaarch64le}"
BSP_SHMEM_DIR="${BSP_SHMEM_DIR:-/media/avijit/1AF632C0F6329C47/QNX_SDP8.0/bsp/BSP_hyp-guest-arm_be-800_SVN1018940_JBN323/src/apps/hypervisor/demos/shmem-guest}"

if [ ! -f "$BSP_SHMEM_DIR/guest_shm.h" ]; then
    echo "ERROR: guest_shm.h not found under BSP_SHMEM_DIR=$BSP_SHMEM_DIR" >&2
    echo "Set BSP_SHMEM_DIR to the directory containing guest_shm.h." >&2
    exit 1
fi

mkdir -p build

"$CXX" -V"$VARIANT" \
    -std=c++11 \
    -Wall -Wextra \
    -Iinclude \
    -I"$BSP_SHMEM_DIR" \
    src/supervisor_state.cpp \
    src/config.cpp \
    src/logger.cpp \
    src/network_utils.cpp \
    src/heartbeat_server.cpp \
    src/qnx_tcp_transport.cpp \
    src/qnx_shared_memory_transport.cpp \
    src/qnx_transport.cpp \
    src/qvm_manager.cpp \
    src/recovery_manager.cpp \
    src/main.cpp \
    -o build/host_supervisor \
    -lsocket \
    -lhyp

printf '%s\n' "Built build/host_supervisor (QNX Host Supervisor v1.2)"
