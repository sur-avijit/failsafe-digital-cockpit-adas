# Failsafe Digital Cockpit & ADAS

A virtualized automotive platform developed on **Raspberry Pi 5 (8GB) using QNX Hypervisor**, integrating an Advanced Driver Assistance System (ADAS) and a Flutter-based Digital Cockpit with automated application and virtual machine recovery.

## Project Overview

Failsafe Digital Cockpit & ADAS demonstrates a resilient automotive computing architecture using QNX Hypervisor. The platform hosts independent QNX and Automotive Grade Linux (AGL) guest virtual machines, each responsible for specific automotive workloads.

The QNX guest runs the ADAS server which interfaces with external sensors and processes sensor data. The AGL guest runs the Flutter-based Digital Cockpit application and a Python based Heartbeat Agent. The Digital Cockpit displays ADAS information received from the QNX guest.

A Host Supervisor running on the QNX Hypervisor host monitors system availability and coordinates application-level and virtual machine-level recovery.

The project explores how virtualization, inter-VM communication, hardware interfacing and automated recovery mechanisms can be combined to build a resilient automotive computing platform.

## System Architecture

The platform consists of three primary execution environments:

### 1. QNX Hypervisor Host

- Runs QNX Hypervisor on Raspberry Pi 5.
- Hosts the QNX and AGL guest virtual machines.
- Runs the Host Supervisor.
- Monitors guest availability and coordinates recovery operations.

### 2. QNX Guest – ADAS Server

- Runs the ADAS server application.
- Interfaces with external sensors through I²C and GPIO passthrough.
- Processes sensor information and provides ADAS telemetry.
- Supports TCP and shared-memory communication modes for ADAS status transfer between the QNX guest and the hypervisor host.

### 3. AGL Guest – Digital Cockpit

- Runs Automotive Grade Linux (AGL unagi).
- Hosts the Flutter-based Digital Cockpit application.
- Runs a Python Heartbeat Agent.
- Receives ADAS telemetry from the QNX guest over TCP through guest-to-guest networking.
- Displays sensor information and ADAS status through the Digital Cockpit interface.

## Key Features

- **Automotive Virtualization:** QNX Hypervisor hosting independent QNX and AGL guest environments.
- **ADAS Sensor Integration:** Hardware interfacing through I²C and GPIO passthrough.
- **Digital Cockpit:** Flutter-based Digital Cockpit displaying ADAS information.
- **Inter-VM Communication:** TCP-based guest-to-guest communication for ADAS telemetry.
- **Flexible ADAS Status Transport:** TCP and shared-memory communication support between the QNX guest and hypervisor host.
- **Application-Level Recovery:** Automatic recovery of the Digital Cockpit application without restarting the AGL guest.
- **Virtual Machine Recovery:** Host Supervisor detects AGL guest shutdown and initiates VM recovery after a configured cooldown period.

## Technology Stack

| Component | Technology |
|---|---|
| Hardware Platform | Raspberry Pi 5B, 8 GB RAM |
| Hypervisor | QNX Hypervisor |
| QNX Development Environment | QNX SDP 8.0 |
| Automotive Guest OS | Automotive Grade Linux (AGL) |
| QNX Guest OS | QNX Neutrino RTOS 8.0 |
| ADAS Server | C / C++ |
| Digital Cockpit | Flutter / Dart |
| Heartbeat Agent | Python |
| Host Supervisor | C++ |
| Communication | TCP/IP and Shared Memory |
| Hardware Interfaces | I²C and GPIO |

## QNX SDP 8.0 API Usage

The project uses QNX Neutrino RTOS and QNX Hypervisor APIs
for native message passing, interrupt handling, shared-memory
communication, hardware access and I²C device control.

For a detailed list of the QNX APIs used, their purpose and
corresponding source-code locations, refer to:

[QNX SDP 8.0 API Usage](docs/QNX_SDP_8.0_API_USAGE.md).


## Repository Structure

The repository is organized into independent modules to keep the ADAS application, Digital Cockpit integration, Host Supervisor, and hypervisor configuration separate.

```text
failsafe_digital_cockpit_adas/
│
├── README.md
├── LICENSE
├── .gitignore
│
├── adas_qnx_server/
│   └── QNX ADAS server source, configuration and build files
│
├── host_supervisor/
│   └── Host Supervisor source, configuration and build files
│
├── agl_image_and_source_configs/
│   └── AGL build configuration, Flutter application and agent
│
├── qnx_hypervisor_configs/
│   ├── build_configs/
│   │   └── QNX_SDP8.0/
│   │       └── bsp/
│   └── qvmconf/
│       ├── agl_guest.qvmconf
│       └── qnx8_arm64_guest.qvmconf
│
├── hardware/
│   └── Hardware-related documentation and resources
│
└── docs/
    └── Project architecture, setup and demonstration documentation
```

## Build and Setup Instructions

Each major software module maintains its own setup and build instructions. Where applicable, a `setup.sh` script is provided to prepare the environment or configure the module.

Refer to the respective module documentation before building or running a component.

| Module | Description | Instructions |
|---|---|---|
| `adas_qnx_server/` | QNX ADAS server | Refer to its README and build instructions |
| `host_supervisor/` | QNX Host Supervisor | Refer to its README and build instructions |
| `agl_image_and_source_configs/` | AGL image configuration and Digital Cockpit integration | Refer to `AGL_BUILD_INSTRUCTIONS.md` |
| `qnx_hypervisor_configs/` | QNX Hypervisor BSP build configuration and guest VM configuration files | See `qnx_hypervisor_configs/build_configs/QNX_SDP8.0/bsp/` for BSP-related configuration and `qnx_hypervisor_configs/qvmconf/` for the AGL and QNX guest definitions |

**Note:** The root README describes the overall platform. Detailed module-specific setup, dependencies, build commands, configuration, and execution procedures are maintained within the respective module directories.

## Demonstration

The demonstration covers the following system capabilities:

1. Starting the ADAS server and Host Supervisor.
2. Reading sensor information and displaying it on the Digital Cockpit.
3. Stopping the Digital Cockpit application and demonstrating automatic application recovery.
4. Shutting down the AGL guest and demonstrating Host Supervisor-driven VM recovery.

## Project Objective

The objective is to explore a resilient, virtualized automotive computing platform that integrates ADAS and Digital Cockpit workloads while demonstrating automated application and VM recovery.

This project is a technology demonstration and is not a certified automotive functional-safety system.

## License

This project is licensed under the terms described in the [LICENSE](LICENSE) file.

Please note that third-party software, vendor SDKs, operating-system components, and external dependencies remain subject to their respective licenses. This project license does not grant rights to those components.
