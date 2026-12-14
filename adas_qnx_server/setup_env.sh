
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
# https://www.apache.org/licenses/LICENSE-2.0
#

# This script must be sourced to preserve the QNX environment
# in the calling shell.

if [[ "${BASH_SOURCE[0]}" == "${0}" ]]; then
    echo "ERROR: This script must be sourced."
    echo "Usage: source ./setup_env.sh"
    exit 1
fi

# ============================================================
# QNX SDP installation configuration
# ============================================================

# Update this path to match the QNX SDP installation directory
# on your build machine.

#QNX_SDP_DIR="/path/to/QNX_SDP8.0"
QNX_SDP_DIR="/media/avijit/1AF632C0F6329C47/QNX_SDP8.0"
export QNX_SDP_DIR
QNX_ENV_SCRIPT="${QNX_SDP_DIR}/qnxsdp-env.sh"


# ============================================================
# Validate QNX installation
# ============================================================

if [[ ! -f "${QNX_ENV_SCRIPT}" ]]; then
    echo "ERROR: QNX SDP environment script not found:"
    echo "       ${QNX_ENV_SCRIPT}"
    echo
    echo "Please edit setup_env.sh and set QNX_SDP_DIR"
    echo "to your QNX SDP 8.0 installation directory."
    return 1
fi

# ============================================================
# Initialize QNX environment
# ============================================================

echo "============================================================"
echo " Initializing QNX SDP 8.0 environment"
echo "============================================================"
echo "QNX SDP directory: ${QNX_SDP_DIR}"
echo

if ! source "${QNX_ENV_SCRIPT}"; then
    echo "ERROR: Failed to initialize QNX SDP environment."
    return 1
fi

# ============================================================
# Verify environment
# ============================================================

if [[ -z "${QNX_HOST:-}" || -z "${QNX_TARGET:-}" ]]; then
    echo "ERROR: QNX environment initialization incomplete."
    echo "Please check your QNX SDP installation."
    return 1
fi

echo "QNX environment initialized successfully."
echo
echo "QNX_HOST   = ${QNX_HOST}"
echo "QNX_TARGET = ${QNX_TARGET}"
echo "MAKEFLAGS  = ${MAKEFLAGS:-not set}"
echo
echo "You can now build the ADAS QNX Server."

