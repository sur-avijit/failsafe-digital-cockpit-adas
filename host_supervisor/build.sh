#!/usr/bin/env bash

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

set -euo pipefail

# ============================================================
# QNX environment validation
# ============================================================

: "${QNX_SDP_DIR:?Source ./setup_env.sh first (QNX_SDP_DIR is not set).}"
: "${QNX_HOST:?Source ./setup_env.sh first (QNX_HOST is not set).}"
: "${QNX_TARGET:?QNX_TARGET is not set.}"

# ============================================================
# Directory and tool configuration
# ============================================================

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "${ROOT_DIR}"

CXX="${QNX_CXX:-q++}"
VARIANT="${QNX_VARIANT:-gcc_ntoaarch64le}"

# The BSP path can be overridden when the shared-memory BSP headers
# are installed outside the QNX SDP directory.
BSP_RELATIVE_PATH="bsp/BSP_hyp-guest-arm_be-800_SVN1018940_JBN323/src/apps/hypervisor/demos/shmem-guest"
BSP_SHMEM_DIR="${BSP_SHMEM_DIR:-${QNX_SDP_DIR}/${BSP_RELATIVE_PATH}}"

BUILD_DIR="${ROOT_DIR}/build"
OBJ_DIR="${BUILD_DIR}/obj"
OUTPUT="${BUILD_DIR}/host_supervisor"

# ============================================================
# Source files
# ============================================================

SOURCES=(
    src/supervisor_state.cpp
    src/config.cpp
    src/logger.cpp
    src/network_utils.cpp
    src/heartbeat_server.cpp
    src/qnx_tcp_transport.cpp
    src/qnx_shared_memory_transport.cpp
    src/qnx_transport.cpp
    src/qvm_manager.cpp
    src/recovery_manager.cpp
    src/main.cpp
)

# ============================================================
# Validate inputs
# ============================================================

if ! command -v "${CXX}" >/dev/null 2>&1; then
    echo "ERROR: QNX C++ compiler not found: ${CXX}" >&2
    echo "Check that QNX SDP is initialized with: source ./setup_env.sh" >&2
    exit 1
fi

if [[ ! -d "${QNX_HOST}" ]]; then
    echo "ERROR: QNX_HOST directory does not exist: ${QNX_HOST}" >&2
    exit 1
fi

if [[ ! -d "${QNX_TARGET}" ]]; then
    echo "ERROR: QNX_TARGET directory does not exist: ${QNX_TARGET}" >&2
    exit 1
fi

if [[ ! -f "include/supervisor.hpp" ]]; then
    echo "ERROR: include/supervisor.hpp not found." >&2
    exit 1
fi

if [[ ! -f "${BSP_SHMEM_DIR}/guest_shm.h" ]]; then
    echo "ERROR: guest_shm.h not found under BSP_SHMEM_DIR=${BSP_SHMEM_DIR}" >&2
    echo "Set BSP_SHMEM_DIR to the directory containing guest_shm.h." >&2
    exit 1
fi

for source in "${SOURCES[@]}"; do
    if [[ ! -f "${source}" ]]; then
        echo "ERROR: Required source file not found: ${source}" >&2
        exit 1
    fi
done

# ============================================================
# Parallel build configuration
# ============================================================

if [[ -z "${JOBS:-}" ]]; then
    if command -v nproc >/dev/null 2>&1; then
        JOBS="$(nproc)"
    elif command -v getconf >/dev/null 2>&1; then
        JOBS="$(getconf _NPROCESSORS_ONLN 2>/dev/null || printf '1')"
    else
        JOBS=1
    fi
fi

if [[ ! "${JOBS}" =~ ^[1-9][0-9]*$ ]]; then
    echo "ERROR: JOBS must be a positive integer; received '${JOBS}'." >&2
    exit 1
fi

# Do not start more compiler processes than there are source files.
if (( JOBS > ${#SOURCES[@]} )); then
    JOBS="${#SOURCES[@]}"
fi

mkdir -p "${OBJ_DIR}"

CXXFLAGS=(
    "-V${VARIANT}"
    -std=c++11
    -Wall
    -Wextra
    -Iinclude
    "-I${BSP_SHMEM_DIR}"
)

OBJECTS=()
PIDS=()

wait_for_batch()
{
    local failed=0
    local pid

    for pid in "${PIDS[@]}"; do
        if wait "${pid}"; then
            :
        else
            failed=1
        fi
    done

    PIDS=()
    return "${failed}"
}

# ============================================================
# Display build configuration
# ============================================================

echo "============================================================"
echo " QNX Host Supervisor Build"
echo "============================================================"
echo "QNX SDP       : ${QNX_SDP_DIR}"
echo "Compiler      : ${CXX}"
echo "QNX variant   : ${VARIANT}"
echo "Parallel jobs : ${JOBS}"
echo "BSP headers   : ${BSP_SHMEM_DIR}"
echo "Build output  : ${OUTPUT}"
echo

# Remove a previous executable so a failed build cannot leave an older
# binary at the expected output path.
rm -f -- "${OUTPUT}"

# ============================================================
# Compile source files in parallel
# ============================================================

for source in "${SOURCES[@]}"; do
    filename="${source##*/}"
    object="${OBJ_DIR}/${filename%.cpp}.o"
    OBJECTS+=("${object}")

    (
        printf '[CXX] %s\n' "${source}"
        "${CXX}" "${CXXFLAGS[@]}" -c "${source}" -o "${object}"
    ) &

    PIDS+=("$!")

    # Wait for this batch before launching more jobs. Compilation within
    # each batch is concurrent, while the number of active jobs is bounded.
    if (( ${#PIDS[@]} >= JOBS )); then
        if ! wait_for_batch; then
            echo "ERROR: One or more C++ compilation jobs failed." >&2
            exit 1
        fi
    fi
done

if (( ${#PIDS[@]} > 0 )); then
    if ! wait_for_batch; then
        echo "ERROR: One or more C++ compilation jobs failed." >&2
        exit 1
    fi
fi

# ============================================================
# Link executable after all compilation jobs succeed
# ============================================================

echo
echo "[LINK] ${OUTPUT}"
"${CXX}" "-V${VARIANT}" -std=c++11 \
    "${OBJECTS[@]}" \
    -o "${OUTPUT}" \
    -lsocket \
    -lhyp

printf '\n%s\n' "Built ${OUTPUT} (QNX Host Supervisor)"
