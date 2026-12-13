# ADAS QNX Server v1.1

Modular source layout derived from the supplied `adas_qnx_server_v1_0.cpp`.

## Source layout

- `app/include/adas_server.hpp` — shared types, constants, QNX/ST headers, and module interfaces.
- `app/app/src/main.cpp` — argument/config handling, worker startup, signal wait, ordered shutdown.
- `app/src/state.cpp` — single definitions for process-wide state.
- `app/src/telemetry.cpp` — JSON status text helpers and dashboard NDJSON serialization.
- `app/src/gpio_hcsr04.cpp` — RP1 GPIO MMIO, LEDs, and HC-SR04 acquisition.
- `app/src/mpu_sensor.cpp` — MPU-compatible I2C access, initialization, sampling, jerk.
- `app/src/vl53l1x_sensor.cpp` — independent VL53L1X acquisition worker.
- `app/src/sensor_pipeline.cpp` — sensor fusion, severity hysteresis, producer and QNX IPC receiver.
- `app/src/tcp_publisher.cpp` — AGL TCP publisher and bounded latest-snapshot delivery.
- `app/src/supervisor_client.cpp` — QNX shared-memory reporting and TCP fallback to Host Supervisor.
- `app/src/runtime.cpp` — watchdog, socket/channel setup, real-time thread helper, cleanup.
- `app/src/config.cpp` — flat JSON config parsing and usage output.

## Build

Run from the extracted project directory on the QNX SDP 8.0 AArch64 build environment:

```sh
./build/build_adas_v1_1_qnx.sh
```

The v1.1 build script now follows the supplied v1.0 build procedure:

- Uses `qcc` to compile the VL53L1X C sources and `q++` to compile/link the modular C++ application.
- Uses `-Vgcc_ntoaarch64le`, `_QNX_SOURCE`, GNU C11 for the VL53L1X sources, and C++17 for the application.
- Compiles the same QNX VL53L1X platform adapter and core source list as v1.0. ST's stock `platform/src/vl53l1_platform.c` is not used.
- Retains the v1.0 link libraries: `-lsocket -lm`, matching the original link inputs.

Build inputs and overrides:

- `QCC` (default `qcc`)
- `QXX` (default `q++`)
- `QNX_VARIANT` (default `gcc_ntoaarch64le`)
- `VL53_ROOT` (default project root; must contain `core/` and `platform/`)
- `BSP_SHMEM_DIR` (defaults to the shared-memory header directory used in the supplied v1.0 script; set it to the directory containing `guest_shm.h` on another machine)

The uploaded v1.0 script establishes the VL53L1X source list and shared-memory include path, but the uploaded v1.1 source package does not itself contain the external `core/`, `platform/`, or BSP shared-memory directories. Keep/provide those dependencies in the build environment, or set `VL53_ROOT` and `BSP_SHMEM_DIR` accordingly.

The separate `build_qnx.sh` supplied with the uploads builds the standalone `vl53l1x_ranging_test`; it is a sensor validation build, not the ADAS server build, so it is not invoked by this script.

## Behaviour preservation notes

This is a source-organization refactor, not a functional redesign. The sensor thresholds, sensor cadences, GPIO assignments, I2C settings, JSON field names/schema, TCP ports/defaults, shared-memory ABI, supervisor status format, watchdog policy, signal handling, worker startup order, and shutdown order were carried over from the supplied v1.0 source.

The generated project has not been compiled with QNX SDP 8.0 in this environment. Please run the build on the target QNX toolchain and share the first compiler/linker output if any adjustment is needed.
