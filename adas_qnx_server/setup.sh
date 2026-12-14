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
# Directory configuration
# ============================================================

MODULE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CORE_DIR="${MODULE_DIR}/core"
PLATFORM_DIR="${MODULE_DIR}/platform"
QNX_PLATFORM_ADAPTER="${PLATFORM_DIR}/vl53l1_platform_qnx.c"

TEMP_DIR="$(mktemp -d)"
EXTRACT_DIR="${TEMP_DIR}/extracted"

cleanup()
{
    rm -rf -- "${TEMP_DIR}"
}
trap cleanup EXIT

# ============================================================
# Display setup information
# ============================================================

echo "============================================================"
echo " ADAS QNX Server - Source Setup"
echo "============================================================"
echo "Source package: STSW-IMG007"
echo "Module        : ${MODULE_DIR}"
echo

# ============================================================
# Step 1: Validate input
# ============================================================

echo "[1/5] Validating STSW-IMG007 package..."

if [[ $# -ne 1 ]]; then
    echo "ERROR: STSW-IMG007 ZIP file is required."
    echo
    echo "Usage:"
    echo "  ./setup.sh /path/to/STSW-IMG007.zip"
    echo
    echo "Download STSW-IMG007 from:"
    echo "  https://www.st.com/en/embedded-software/stsw-img007.html"
    exit 1
fi

ZIP_INPUT="$1"
if [[ ! -f "${ZIP_INPUT}" ]]; then
    echo "ERROR: STSW-IMG007 ZIP file not found: ${ZIP_INPUT}"
    exit 1
fi

if ! command -v unzip >/dev/null 2>&1; then
    echo "ERROR: unzip utility is not installed."
    echo "Install it using: sudo apt install unzip"
    exit 1
fi

if ! command -v python3 >/dev/null 2>&1; then
    echo "ERROR: python3 is required by this setup script."
    exit 1
fi

STSW_ZIP="$(cd "$(dirname "${ZIP_INPUT}")" && pwd)/$(basename "${ZIP_INPUT}")"

if [[ ! -f "${QNX_PLATFORM_ADAPTER}" ]]; then
    echo "ERROR: Project-specific QNX adapter not found:"
    echo "  ${QNX_PLATFORM_ADAPTER}"
    echo "The adapter must be present in the repository before setup."
    exit 1
fi

echo "Package: ${STSW_ZIP}"

# ============================================================
# Step 2: Extract and locate STSW-IMG007 API directory
# ============================================================

echo
echo "[2/5] Extracting STSW-IMG007 package..."
mkdir -p "${EXTRACT_DIR}"
unzip -q "${STSW_ZIP}" -d "${EXTRACT_DIR}"

API_ROOTS=()
while IFS= read -r -d '' candidate; do
    if [[ -d "${candidate}/core/inc" &&
          -d "${candidate}/core/src" &&
          -d "${candidate}/platform/inc" &&
          -d "${candidate}/platform/src" ]]; then
        API_ROOTS+=("${candidate}")
    fi
done < <(find "${EXTRACT_DIR}" -type d -iname "API" -print0)

if [[ ${#API_ROOTS[@]} -ne 1 ]]; then
    echo "ERROR: Expected exactly one API directory with the STSW-IMG007 layout."
    echo "Found: ${#API_ROOTS[@]}"
    echo "Expected: API/core/{inc,src} and API/platform/{inc,src}"
    exit 1
fi

API_DIR="${API_ROOTS[0]}"
UPSTREAM_CORE="${API_DIR}/core"
UPSTREAM_PLATFORM="${API_DIR}/platform"

echo "API directory: ${API_DIR}"

# ============================================================
# Step 3: Validate and install vendor source files
# ============================================================

echo
echo "[3/5] Validating and installing STSW-IMG007 sources..."

required_files=(
    "${UPSTREAM_CORE}/inc/vl53l1_api.h"
    "${UPSTREAM_CORE}/src/vl53l1_api.c"
    "${UPSTREAM_CORE}/src/vl53l1_wait.c"
    "${UPSTREAM_PLATFORM}/inc/vl53l1_types.h"
    "${UPSTREAM_PLATFORM}/inc/vl53l1_platform.h"
    "${UPSTREAM_PLATFORM}/src/vl53l1_platform_init.c"
    "${UPSTREAM_PLATFORM}/src/vl53l1_platform_log.c"
)

for file in "${required_files[@]}"; do
    if [[ ! -f "${file}" ]]; then
        echo "ERROR: Required STSW-IMG007 file not found: ${file}"
        exit 1
    fi
done

# Replace only the vendor source directories. Do not remove the complete
# platform directory: platform/vl53l1_platform_qnx.c is project-specific.
rm -rf -- \
    "${CORE_DIR}/inc" \
    "${CORE_DIR}/src" \
    "${PLATFORM_DIR}/inc" \
    "${PLATFORM_DIR}/src"

mkdir -p \
    "${CORE_DIR}/inc" \
    "${CORE_DIR}/src" \
    "${PLATFORM_DIR}/inc" \
    "${PLATFORM_DIR}/src"

cp -a "${UPSTREAM_CORE}/inc/." "${CORE_DIR}/inc/"
cp -a "${UPSTREAM_CORE}/src/." "${CORE_DIR}/src/"
cp -a "${UPSTREAM_PLATFORM}/inc/." "${PLATFORM_DIR}/inc/"
cp -a "${UPSTREAM_PLATFORM}/src/." "${PLATFORM_DIR}/src/"

echo "STSW-IMG007 core and platform source files copied."

# ============================================================
# Step 4: Apply QNX compatibility adjustments
# ============================================================

echo
echo "[4/5] Applying QNX compatibility adjustments..."

python3 - \
    "${PLATFORM_DIR}/inc/vl53l1_types.h" \
    "${PLATFORM_DIR}/inc/vl53l1_platform.h" \
    "${CORE_DIR}/src/vl53l1_wait.c" <<'PYTHON'
import pathlib
import re
import sys

if len(sys.argv) != 4:
    sys.exit("ERROR: Internal setup argument error.")

types_path = pathlib.Path(sys.argv[1])
platform_path = pathlib.Path(sys.argv[2])
wait_path = pathlib.Path(sys.argv[3])

# ------------------------------------------------------------
# Adjustment 1:
# Remove ST's fallback integer typedef block and use the
# standard integer types supplied by the QNX toolchain.
# ------------------------------------------------------------
types_source = types_path.read_text()

start_pattern = re.compile(
    r"^[ \t]*#if[ \t]+!defined\(STDINT_H\)[^\n]*$",
    re.MULTILINE,
)
end_pattern = re.compile(
    r"^[ \t]*#endif[ \t]*/\*[ \t]*_STDINT_H[ \t]*\*/[ \t]*$",
    re.MULTILINE,
)

starts = list(start_pattern.finditer(types_source))
ends = list(end_pattern.finditer(types_source))

if len(starts) == 1 and len(ends) == 1 and starts[0].start() < ends[0].start():
    # Remove the complete conditional block, including its pragma,
    # explanatory comments and all fallback typedef declarations.
    block_end = ends[0].end()
    if block_end < len(types_source) and types_source[block_end:block_end + 1] == "\n":
        block_end += 1
    types_source = types_source[:starts[0].start()] + types_source[block_end:]
elif starts or ends:
    sys.exit(
        "ERROR: Could not safely identify the complete ST integer typedef block "
        "in vl53l1_types.h. No partial edit was made."
    )
else:
    # Idempotent case: the block was already removed.
    if re.search(r"typedef\s+unsigned\s+long\s+long\s+uint64_t\s*;", types_source):
        sys.exit(
            "ERROR: Legacy uint64_t fallback typedef remains, but its block "
            "could not be identified safely."
        )

# Ensure the standard header is explicitly included.
stdint_include = re.compile(
    r"^[ \t]*#[ \t]*include[ \t]*[<\"]stdint\.h[>\"][ \t]*$",
    re.MULTILINE,
)
if not stdint_include.search(types_source):
    guard_define = re.search(
        r"^[ \t]*#[ \t]*define[ \t]+[A-Za-z_][A-Za-z0-9_]*[^\n]*$",
        types_source,
        re.MULTILINE,
    )
    if guard_define:
        insert_at = guard_define.end()
        types_source = (
            types_source[:insert_at]
            + "\n\n#include <stdint.h>"
            + types_source[insert_at:]
        )
    else:
        types_source = "#include <stdint.h>\n" + types_source

types_path.write_text(types_source)

if not stdint_include.search(types_source):
    sys.exit("ERROR: Failed to ensure <stdint.h> inclusion in vl53l1_types.h.")
if start_pattern.search(types_source) or end_pattern.search(types_source):
    sys.exit("ERROR: ST fallback integer typedef block was not fully removed.")
if re.search(r"typedef\s+unsigned\s+long\s+long\s+uint64_t\s*;", types_source):
    sys.exit("ERROR: Conflicting fallback uint64_t typedef remains.")

print("QNX integer type compatibility applied: using <stdint.h>.")

# ------------------------------------------------------------
# Adjustment 2:
# Change the ST platform declaration to match the existing
# QNX adapter's two-argument implementation.
# ------------------------------------------------------------
platform_source = platform_path.read_text()
prototype_pattern = re.compile(
    r"\bVL53L1_Error\s+VL53L1_GetTickCount\s*\([^;]*?\)\s*;",
    re.DOTALL,
)
prototypes = list(prototype_pattern.finditer(platform_source))

if len(prototypes) != 1:
    sys.exit(
        "ERROR: Expected exactly one VL53L1_GetTickCount declaration "
        f"in vl53l1_platform.h; found {len(prototypes)}."
    )

new_prototype = (
    "VL53L1_Error VL53L1_GetTickCount("
    "VL53L1_Dev_t *pdev, uint32_t *ptime_ms);"
)
platform_source = (
    platform_source[:prototypes[0].start()]
    + new_prototype
    + platform_source[prototypes[0].end():]
)
platform_path.write_text(platform_source)

signature_check = re.compile(
    r"\bVL53L1_Error\s+VL53L1_GetTickCount\s*\(\s*"
    r"VL53L1_Dev_t\s*\*\s*pdev\s*,\s*"
    r"uint32_t\s*\*\s*ptime_ms\s*\)\s*;",
    re.DOTALL,
)
if len(signature_check.findall(platform_source)) != 1:
    sys.exit("ERROR: Two-argument GetTickCount declaration verification failed.")

print("QNX platform API compatibility applied: two-argument GetTickCount declaration.")

# ------------------------------------------------------------
# Preserve the existing core compatibility adjustment:
# calls in VL53L1_poll_for_firmware_ready() pass Dev as the
# first argument, matching the QNX adapter and declaration.
# ------------------------------------------------------------
wait_source = wait_path.read_text()
function_match = re.search(
    r"VL53L1_Error\s+VL53L1_poll_for_firmware_ready\s*"
    r"\([^)]*\)\s*\{.*?^\}",
    wait_source,
    re.MULTILINE | re.DOTALL,
)

if not function_match:
    sys.exit("ERROR: VL53L1_poll_for_firmware_ready() was not found in vl53l1_wait.c.")

function = function_match.group(0)
for variable in ("start_time_ms", "current_time_ms"):
    old_call = re.compile(
        rf"VL53L1_GetTickCount\s*\(\s*&{variable}\s*\)"
    )
    new_call = f"VL53L1_GetTickCount(Dev, &{variable})"
    old_matches = list(old_call.finditer(function))

    if len(old_matches) == 1:
        function = old_call.sub(new_call, function, count=1)
    elif len(old_matches) == 0 and function.count(new_call) == 1:
        pass  # Already patched.
    else:
        sys.exit(
            "ERROR: Expected exactly one one-argument or already-patched "
            f"GetTickCount call for {variable}."
        )

    if function.count(new_call) != 1:
        sys.exit(f"ERROR: Core GetTickCount verification failed for {variable}.")

updated_wait_source = (
    wait_source[:function_match.start()]
    + function
    + wait_source[function_match.end():]
)
wait_path.write_text(updated_wait_source)
print("Core firmware-ready polling calls verified with the two-argument API.")
PYTHON

# ============================================================
# Step 5: Final validation
# ============================================================

echo
echo "[5/5] Validating installed sources..."

for directory in \
    "${CORE_DIR}/inc" \
    "${CORE_DIR}/src" \
    "${PLATFORM_DIR}/inc" \
    "${PLATFORM_DIR}/src"; do
    if [[ ! -d "${directory}" ]]; then
        echo "ERROR: Required destination directory missing: ${directory}"
        exit 1
    fi
done

if [[ ! -f "${QNX_PLATFORM_ADAPTER}" ]]; then
    echo "ERROR: QNX platform adapter is missing: ${QNX_PLATFORM_ADAPTER}"
    exit 1
fi

grep -Fq '#include <stdint.h>' "${PLATFORM_DIR}/inc/vl53l1_types.h" || {
    echo "ERROR: <stdint.h> inclusion check failed."
    exit 1
}

if grep -Fq 'typedef unsigned long long uint64_t;' \
    "${PLATFORM_DIR}/inc/vl53l1_types.h"; then
    echo "ERROR: Conflicting fallback uint64_t typedef remains."
    exit 1
fi

grep -Eq \
    'VL53L1_GetTickCount[[:space:]]*\([[:space:]]*VL53L1_Dev_t[[:space:]]*\*[[:space:]]*pdev[[:space:]]*,[[:space:]]*uint32_t[[:space:]]*\*[[:space:]]*ptime_ms[[:space:]]*\)' \
    "${PLATFORM_DIR}/inc/vl53l1_platform.h" || {
        echo "ERROR: Two-argument GetTickCount declaration check failed."
        exit 1
    }

for variable in start_time_ms current_time_ms; do
    grep -Fq "VL53L1_GetTickCount(Dev, &${variable})" \
        "${CORE_DIR}/src/vl53l1_wait.c" || {
            echo "ERROR: Core GetTickCount call check failed for ${variable}."
            exit 1
        }
done

echo "All source and QNX compatibility checks passed."

echo
echo "============================================================"
echo " STSW-IMG007 source setup completed successfully."
echo "============================================================"
echo
echo "Installed source directories:"
echo "  ${CORE_DIR}/inc"
echo "  ${CORE_DIR}/src"
echo "  ${PLATFORM_DIR}/inc"
echo "  ${PLATFORM_DIR}/src"
echo
echo "Preserved project-specific adapter:"
echo "  ${QNX_PLATFORM_ADAPTER}"
echo
echo "Next steps:"
echo "  1. Initialize QNX environment:"
echo "     source ./setup_env.sh"
echo
echo "  2. Build ADAS QNX Server:"
echo "     ./build/build_adas_qnx.sh"
echo
