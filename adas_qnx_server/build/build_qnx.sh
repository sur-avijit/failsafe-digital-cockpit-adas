#!/bin/sh
set -eu

QXX=${QXX:-qcc}
CC_FLAGS="-Vgcc_ntoaarch64le -D_QNX_SOURCE -std=gnu11 -O2 -Wall -Wextra"
INC="-Icore/inc -Iplatform/inc"
OUT=vl53l1x_ranging_test

$QXX $CC_FLAGS $INC \
  app/src/vl53l1x_ranging_test.c \
  platform/vl53l1_platform_qnx.c \
  platform/src/vl53l1_platform_init.c \
  platform/src/vl53l1_platform_log.c \
  core/src/vl53l1_api.c \
  core/src/vl53l1_api_calibration.c \
  core/src/vl53l1_api_core.c \
  core/src/vl53l1_api_debug.c \
  core/src/vl53l1_api_preset_modes.c \
  core/src/vl53l1_api_strings.c \
  core/src/vl53l1_core.c \
  core/src/vl53l1_core_support.c \
  core/src/vl53l1_error_strings.c \
  core/src/vl53l1_register_funcs.c \
  core/src/vl53l1_silicon_core.c \
  core/src/vl53l1_wait.c \
  -o "$OUT"

echo "Built $OUT"
