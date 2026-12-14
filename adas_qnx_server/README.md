# ADAS QNX Server

The ADAS QNX Server is the core ADAS application running inside the QNX guest VM on the Raspberry Pi 5 QNX Hypervisor platform.

It acquires sensor data, processes sensor information, determines ADAS status and severity, and publishes telemetry to the AGL Digital Cockpit and the Host Supervisor.

The application is organized into modular C++ source files, derived from the original `adas_qnx_server_v1_0.cpp` implementation.

## 1. Source Layout

```text
adas_qnx_server/
├── README.md
├── setup.sh
├── setup_env.sh
├── setup_i2c_port.sh
│
├── app/
│   ├── include/
│   │   └── adas_server.hpp
│   └── src/
│       ├── main.cpp
│       ├── state.cpp
│       ├── telemetry.cpp
│       ├── gpio_hcsr04.cpp
│       ├── mpu_sensor.cpp
│       ├── vl53l1x_sensor.cpp
│       ├── sensor_pipeline.cpp
│       ├── tcp_publisher.cpp
│       ├── supervisor_client.cpp
│       ├── runtime.cpp
│       └── config.cpp
│
├── build/
│   └── build_adas_qnx.sh
│
├── config/
│   ├── adas_qnx_server_shmem.json
│   └── adas_qnx_server_tcp.json
│
├── core/
│   ├── inc/                 # STSW-IMG007 VL53L1X core headers
│   └── src/                 # STSW-IMG007 VL53L1X core sources
│
├── platform/
│   ├── inc/                 # STSW-IMG007 platform headers (QNX-adjusted)
│   ├── src/                 # STSW-IMG007 platform sources
│   └── vl53l1_platform_qnx.c # Project-specific QNX platform adapter
│
└── Doc/
    ├── UM2356-VL53L1X-User_Manual_rev1.pdf
    └── VL53L1X_API.chm
```

The `core/` and vendor portions of `platform/` are populated by `setup.sh` from the official STSW-IMG007 package. The project-specific `platform/vl53l1_platform_qnx.c` is maintained in this repository and is not replaced by the setup script.

### Source Module Responsibilities

| Source file | Responsibility |
|---|---|
| `main.cpp` | Argument/configuration handling, worker startup, signal wait and ordered shutdown |
| `state.cpp` | Single definitions for process-wide state |
| `telemetry.cpp` | JSON status helpers and dashboard NDJSON serialization |
| `gpio_hcsr04.cpp` | RP1 GPIO MMIO, LEDs and HC-SR04 acquisition |
| `mpu_sensor.cpp` | MPU-compatible I2C access, initialization, sampling and jerk |
| `vl53l1x_sensor.cpp` | Independent VL53L1X acquisition worker |
| `sensor_pipeline.cpp` | Sensor fusion, severity hysteresis, producer and QNX IPC receiver |
| `tcp_publisher.cpp` | AGL TCP publisher and bounded latest-snapshot delivery |
| `supervisor_client.cpp` | QNX shared-memory reporting and TCP fallback to Host Supervisor |
| `runtime.cpp` | Watchdog, socket/channel setup, real-time thread helper and cleanup |
| `config.cpp` | Flat JSON configuration parsing and usage output |

## 2. Prerequisites

The following development environment is required:

- QNX SDP 8.0.
- AArch64 QNX cross-compilation toolchain.
- Linux (Ubuntu 22.04 LTS) build machine.
- `unzip` utility.
- Python 3.
- QNX Hypervisor shared-memory guest BSP source files.
- Official STSW-IMG007 software package for the VL53L1X API and platform layer.

The build scripts use `qcc` and `q++` supplied by the QNX SDP installation.

## 3. Initial Source Setup

The VL53L1X API and platform source files are obtained from the official STMicroelectronics **STSW-IMG007** package. The setup script does not retrieve VL53L1X source code from the Zephyr Project or any Git repository.

### 3.1 Obtain STSW-IMG007

Users must register or sign in on the STMicroelectronics website and request/download STSW-IMG007:

[STSW-IMG007 - VL53L1X API](https://www.st.com/en/embedded-software/stsw-img007.html)

After downloading and extracting the package, the relevant directory structure is:

```text
STSW-IMG007/
├── API/
│   ├── core/
│   │   ├── inc/
│   │   └── src/
│   └── platform/
│       ├── inc/
│       └── src/
├── Doc/
└── README.txt
```

Keep the downloaded ZIP file on the Linux build machine. There is no need to manually copy files from the package into the repository.

### 3.2 Run the source setup script

Run `setup.sh` from the `adas_qnx_server` module directory and pass the path to the downloaded STSW-IMG007 ZIP file:

```bash
./setup.sh /path/to/STSW-IMG007.zip
```

For example, if the package is in the user's Downloads directory:

```bash
./setup.sh ~/Downloads/STSW-IMG007.zip
```

The setup script performs the following operations:

1. Validates the ZIP file and checks that `unzip` and Python 3 are available.
2. Extracts STSW-IMG007 into a temporary directory and locates its `API` directory. It accepts the package's `API` directory name without depending on its capitalization.
3. Checks for the expected VL53L1X core and platform files.
4. Copies the complete `API/core/inc` and `API/core/src` contents into the project's `core/inc` and `core/src` directories.
5. Copies the complete `API/platform/inc` and `API/platform/src` contents into the project's `platform/inc` and `platform/src` directories.
6. Applies the QNX compatibility adjustments described below and verifies the resulting source files.
7. Removes the temporary extracted package when setup finishes.

### 3.3 QNX compatibility adjustments applied by setup.sh

The official STSW-IMG007 source is adjusted for the QNX build in three places:

**1. Standard integer types — `platform/inc/vl53l1_types.h`**

The script removes ST's fallback integer typedef block, including its conditional compilation guard, diagnostic pragma, comments and typedef declarations. It ensures that the header explicitly includes:

```c
#include <stdint.h>
```

This allows the QNX toolchain's standard header to provide the integer types instead of redeclaring types such as `uint64_t`.

**2. Platform API declaration — `platform/inc/vl53l1_platform.h`**

The STSW-IMG007 declaration of `VL53L1_GetTickCount()` is changed to match the existing QNX platform adapter:

```c
VL53L1_Error VL53L1_GetTickCount(
    VL53L1_Dev_t *pdev,
    uint32_t *ptime_ms);
```

**3. Firmware-ready polling calls — `core/src/vl53l1_wait.c`**

Inside `VL53L1_poll_for_firmware_ready()`, the two `VL53L1_GetTickCount()` calls are adjusted to pass the device pointer:

```c
VL53L1_GetTickCount(Dev, &start_time_ms);
VL53L1_GetTickCount(Dev, &current_time_ms);
```

These changes align the STSW-IMG007 platform declaration and core calls with the existing two-argument implementation in `platform/vl53l1_platform_qnx.c`.

**Important:** The setup script replaces the vendor source directories `core/inc`, `core/src`, `platform/inc` and `platform/src` with files from the supplied STSW-IMG007 package before applying the QNX adjustments. Any local modifications made inside those vendor directories will therefore be overwritten. The script does not remove or overwrite `platform/vl53l1_platform_qnx.c`.

Run `setup.sh` when initially preparing the source tree or when retrieving/replacing the STSW-IMG007 source files. It prepares the source tree but does not build the application.

## 4. QNX SDP Environment Configuration

Before building, configure the local QNX SDP installation path.

Open:

```text
setup_env.sh
```

Update `QNX_SDP_DIR` to point to the QNX SDP 8.0 installation directory on your Linux build machine.

For example:

```bash
QNX_SDP_DIR="/path/to/QNX_SDP8.0"
export QNX_SDP_DIR
```

The `export` is important because the build script runs as a separate process and needs access to this variable.

The environment script invokes:

```bash
source "${QNX_SDP_DIR}/qnxsdp-env.sh"
```

This initializes the QNX environment variables, including:

- `QNX_HOST`
- `QNX_TARGET`
- `MAKEFLAGS`

Initialize the environment from the module directory:

```bash
source ./setup_env.sh
```

**Note:** The script must be sourced, not executed, so that the QNX environment remains available in the current shell.

## 5. Shared-Memory BSP Configuration

The ADAS QNX Server uses the QNX Hypervisor shared-memory interface to communicate with the Host Supervisor.

The build requires the directory containing `guest_shm.h`.

Open:

```text
build/build_adas_qnx.sh
```

Check the `BSP_SHMEM_DIR` configuration.

The default path should be based on the local QNX SDP installation:

```bash
BSP_SHMEM_DIR="${BSP_SHMEM_DIR:-${QNX_SDP_DIR}/bsp/BSP_hyp-guest-arm_be-800_SVN1018940_JBN323/src/apps/hypervisor/demos/shmem-guest}"
```

If the BSP source is located elsewhere, update the path or provide the `BSP_SHMEM_DIR` environment variable before building.

For example:

```bash
export BSP_SHMEM_DIR="/path/to/shmem-guest"
```

The configured directory must contain the required `guest_shm.h` header.

**Important:** The QNX SDP installation directory and the BSP source directory may differ between development machines. Verify this path before building.

## 6. Build ADAS QNX Server

After completing the source setup and environment configuration, build the application:

```bash
./build/build_adas_qnx.sh
```

The build script performs the following operations:

- Uses `qcc` to compile the VL53L1X C sources.
- Uses `q++` to compile and link the modular C++ application.
- Uses `-Vgcc_ntoaarch64le` as the default QNX compiler variant.
- Uses `_QNX_SOURCE`.
- Compiles VL53L1X sources using GNU C11.
- Compiles the application using C++17.
- Uses the custom QNX VL53L1X platform adapter, `platform/vl53l1_platform_qnx.c`.
- Links the application with `-lsocket` and `-lm`.

The generic ST platform implementation `platform/src/vl53l1_platform.c` is not used by the QNX build. The build uses the project-specific QNX adapter instead.

### Build Configuration and Overrides

| Variable | Purpose |
|---|---|
| `QNX_SDP_DIR` | QNX SDP 8.0 installation directory |
| `QCC` | C compiler; defaults to `qcc` |
| `QXX` | C++ compiler; defaults to `q++` |
| `QNX_VARIANT` | QNX compiler variant; defaults to `gcc_ntoaarch64le` |
| `VL53_ROOT` | VL53L1X source root; defaults to the project root |
| `BSP_SHMEM_DIR` | Directory containing the shared-memory BSP header |

## 7. Build Procedure Summary

For a fresh checkout, follow these steps in order:

```bash
# 1. Download STSW-IMG007 from ST and prepare the source tree
./setup.sh /path/to/STSW-IMG007.zip

# 2. Initialize the QNX SDP environment
source ./setup_env.sh

# 3. Build the ADAS QNX Server
./build/build_adas_qnx.sh
```

For subsequent builds in the same prepared workspace, the source setup step is not required:

```bash
source ./setup_env.sh
./build/build_adas_qnx.sh
```

The build can be repeated independently without extracting or copying STSW-IMG007 again.


## 8. Configuration Files

The module provides two configuration files:

| Configuration file | Purpose |
|---|---|
| `config/adas_qnx_server_shmem.json` | Configuration for shared-memory communication with the Host Supervisor |
| `config/adas_qnx_server_tcp.json` | Configuration for TCP-based communication with the Host Supervisor |

Select the appropriate configuration when launching the ADAS QNX Server.

## 9. Deployment and Execution on QNX Guest

After a successful build, transfer the generated ADAS QNX Server executable and the selected configuration file from the Linux build machine to the QNX guest VM.

### 9.1 Transfer the Executable and Configuration

Use SCP to transfer the generated binary to the QNX guest:

```bash
scp <build-output-path>/<adas-server-binary> root@<QNX-GUEST-IP>:/root/
```

Transfer the configuration json file for the selected communication mode as well. For example, for shared-memory communication:

```bash
scp config/adas_qnx_server_shmem.json qnxuser@<QNX-GUEST-IP>:/data/home/qnxuser/
```

For TCP-based communication, transfer `config/adas_qnx_server_tcp.json` instead.

Replace the executable path and QNX guest IP address with the values applicable to your environment.

### 9.2 Configure I2C Interface

Before starting the ADAS QNX Server, configure the I2C interface on the QNX guest.

Log in to the QNX guest with <qnxuser> and switch to the root user:

```bash
su
```

Navigate to the directory containing `setup_i2c_port.sh` and execute:

```bash
./setup_i2c_port.sh
```

The script performs the following operations:

- Configures GPIO2 and GPIO3 for I2C1 alternate-function operation with pull-up mode.
- Initializes the Raspberry Pi 5 I2C controller.
- Checks communication with the MPU6050 (I2C address `0x68`).
- Checks communication with the VL53L1X (I2C address `0x29`).

**Important:** Execute this script after every QNX guest boot and before starting the ADAS QNX Server. The GPIO and I2C controller configuration may not persist across guest reboots.

### 9.3 Run the ADAS QNX Server

Ensure that you switch to root user after login with <qnxuser> credential on the QNX guest.

Execute the transferred binary with the selected configuration file:

```bash
chmod +x /data/home/qnxuser/adas_qnx_server
./adas_qnx_server --config /data/home/qnxuser/adas_qnx_server_shmem.json
```

Use the configuration file corresponding to the selected communication mode.


## 10. Sensor Validation

The VL53L1X sensor implementation uses the QNX-specific platform adapter:

```text
platform/vl53l1_platform_qnx.c
```

ST's generic `platform/src/vl53l1_platform.c` is not used by the ADAS QNX Server build.

The separate `build_qnx.sh` supplied with the sensor sources builds the standalone `vl53l1x_ranging_test`. This is a sensor validation application and is separate from the ADAS QNX Server build.

## 11. License and Third-Party Sources

The ADAS QNX Server project code is licensed under the Apache License 2.0, as stated in the repository's root `LICENSE` file.

The VL53L1X core and platform files are obtained from STMicroelectronics STSW-IMG007. These third-party files retain their applicable ST licensing terms and notices. Review the STSW-IMG007 `README.txt`, source-file headers and applicable ST software licence terms before using or redistributing those files. The project's Apache 2.0 licence does not automatically replace or override the licence applicable to STSW-IMG007.
