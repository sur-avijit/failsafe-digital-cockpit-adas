## QNX SDP 8.0 and Hypervisor APIs Used

The project uses QNX Neutrino RTOS and QNX Hypervisor APIs for inter-process communication, interrupt handling, hardware access, I²C communication and shared-memory-based communication between the QNX ADAS guest and the Hypervisor host.

The following table highlights the key QNX-specific APIs and interfaces used in the implementation.

| QNX API / Interface | Purpose in the Project | Implementation |
|---|---|---|
| `ChannelCreate()`, `ChannelCreate_r()` | Creates QNX message-passing channels for inter-process communication. | ADAS Server, Host Supervisor |
| `ConnectAttach()`, `ConnectAttach_r()` | Establishes connections to QNX channels. | ADAS Server, Host Supervisor |
| `MsgSend()`, `MsgReceive()`, `MsgReply()`, `MsgError()` | Implements synchronous message passing for communication between ADAS processing components. | ADAS Server |
| `MsgSendPulse()`, `MsgReceivePulse()` | Provides lightweight asynchronous notifications for timers, shutdown events and shared-memory notifications. | ADAS Server, Host Supervisor |
| `InterruptAttachEvent()`, `InterruptUnmask()`, `InterruptDetach()` | Handles interrupt-driven notifications associated with shared-memory communication. | ADAS Server |
| `hyp_shm_create()`, `hyp_shm_attach_ext()` | Creates and attaches to QNX Hypervisor shared-memory regions. | Host Supervisor |
| `hyp_shm_status()`, `hyp_shm_idx()`, `hyp_shm_size()`, `hyp_shm_data()`, `hyp_shm_name()`, `hyp_shm_detach()` | Retrieves shared-memory information, accesses mapped data and manages attachment lifecycle. | Host Supervisor |
| `ThreadCtl()` and `_NTO_TCTL_IO` | Requests I/O privileges for low-level hardware access. | ADAS Server |
| `mmap_device_memory()`, `in32()`, `out32()` | Maps and accesses Raspberry Pi RP1 GPIO registers. | ADAS Server |
| `ClockCycles()`, `SYSPAGE_ENTRY()` | Provides high-resolution timing for ultrasonic sensor pulse measurement. | ADAS Server |
| `devctl()`, `DCMD_I2C_SENDRECV` | Performs I²C device-control transactions for sensor communication. | ADAS Server |
| `TimerTimeout()` | Configures timeouts for blocking I²C device-control operations. | ADAS Server |

**Related QNX implementation files:**

- `adas_qnx_server/app/src/` – Neutrino IPC, interrupt handling, hardware access and sensor communication.
- `qnx_host_supervisor/src/qnx_shared_memory_transport.cpp` – QNX Hypervisor shared-memory implementation.
- `qnx_host_supervisor/src/qnx_transport.cpp` – Supervisor transport notification mechanism.

The project also uses standard POSIX threads, timers and TCP socket interfaces provided by the QNX environment. These are not listed above as QNX-specific APIs.

For detailed implementation and build instructions, refer to the individual module READMEs.
