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

# This script must be sourced so that QNX environment variables remain
# available in the calling shell.
if [[ "${BASH_SOURCE[0]}" == "${0}" ]]; then
    echo "ERROR: This script must be sourced, not executed." >&2
    echo "Usage: source ./setup_env.sh" >&2
    exit 1
fi

# ============================================================
# QNX SDP configuration
# ============================================================

# Update this path for the QNX SDP 8.0 installation on your build machine.
# An already-exported QNX_SDP_DIR takes precedence, allowing callers to
# configure the path without editing this file.
#QNX_SDP_DIR="${QNX_SDP_DIR:-/path/to/QNX_SDP8.0}"
QNX_SDP_DIR="/media/avijit/1AF632C0F6329C47/QNX_SDP8.0"
export QNX_SDP_DIR
QNX_ENV_SCRIPT="${QNX_SDP_DIR}/qnxsdp-env.sh"

if [[ ! -f "${QNX_ENV_SCRIPT}" ]]; then
    echo "ERROR: QNX environment script not found:" >&2
    echo "  ${QNX_ENV_SCRIPT}" >&2
    echo >&2
    echo "Edit QNX_SDP_DIR in setup_env.sh or export it before sourcing:" >&2
    echo "  export QNX_SDP_DIR=/path/to/QNX_SDP8.0" >&2
    return 1
fi

# ============================================================
# Initialize QNX environment
# ============================================================

echo "Initializing QNX SDP environment..."
echo "QNX SDP directory: ${QNX_SDP_DIR}"

if ! source "${QNX_ENV_SCRIPT}"; then
    echo "ERROR: Failed to source ${QNX_ENV_SCRIPT}" >&2
    return 1
fi

# Verify the environment variables required by build.sh.
if [[ -z "${QNX_HOST:-}" || ! -d "${QNX_HOST}" ]]; then
    echo "ERROR: QNX_HOST was not initialized correctly." >&2
    return 1
fi

if [[ -z "${QNX_TARGET:-}" || ! -d "${QNX_TARGET}" ]]; then
    echo "ERROR: QNX_TARGET was not initialized correctly." >&2
    return 1
fi

# ============================================================
# Host Supervisor build configuration
# ============================================================

# The default location corresponds to the shared-memory guest BSP headers
# distributed with the QNX SDP installation. Override this when the BSP
# source tree is installed elsewhere.
BSP_SHMEM_DIR="${BSP_SHMEM_DIR:-${QNX_SDP_DIR}/bsp/BSP_hyp-guest-arm_be-800_SVN1018940_JBN323/src/apps/hypervisor/demos/shmem-guest}"
export BSP_SHMEM_DIR

# Keep the compiler variant configurable while providing the project's
# default AArch64 little-endian QNX target.
QNX_VARIANT="${QNX_VARIANT:-gcc_ntoaarch64le}"
export QNX_VARIANT

# ============================================================
# Display initialized environment
# ============================================================

echo
echo "QNX environment initialized successfully."
echo "  QNX_HOST       : ${QNX_HOST}"
echo "  QNX_TARGET     : ${QNX_TARGET}"
echo "  QNX_VARIANT    : ${QNX_VARIANT}"
echo "  BSP_SHMEM_DIR  : ${BSP_SHMEM_DIR}"

if [[ ! -f "${BSP_SHMEM_DIR}/guest_shm.h" ]]; then
    echo "WARNING: guest_shm.h was not found at the configured BSP path." >&2
    echo "         Set BSP_SHMEM_DIR to the directory containing guest_shm.h before building." >&2
else
    echo "  BSP header     : guest_shm.h found"
fi

echo
echo "Next step: ./build.sh"
