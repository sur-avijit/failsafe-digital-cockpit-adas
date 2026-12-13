# QNX Host Supervisor v1.2

This release modularizes the supplied v1.0 implementation. The refactor is intentionally conservative: protocol formats, configuration keys/defaults, command-line options, QNX shared-memory ABI usage, restart-state/lock paths, and recovery decision logic are retained. The startup banner identifies this release as v1.2.

## Source layout

- `include/supervisor.hpp` — shared declarations and configuration/state interfaces.
- `src/supervisor_state.cpp` — single definitions of process-wide shared state.
- `src/config.cpp` — configuration loading and validation.
- `src/logger.cpp` — serialized console/file logging.
- `src/network_utils.cpp` — socket helpers and line-oriented protocol utilities.
- `src/heartbeat_server.cpp` — AGL heartbeat, AGL command requests, and cockpit status state.
- `src/qnx_tcp_transport.cpp` — QNX guest TCP report receiver.
- `src/qnx_shared_memory_transport.cpp` — QNX shared-memory receiver and status record parser.
- `src/qnx_transport.cpp` — TCP/shared-memory transport selection and shutdown wakeup.
- `src/qvm_manager.cpp` — QVM process discovery and observation-only monitor.
- `src/recovery_manager.cpp` — graceful shutdown, detached QVM launch, cooldown/lock, and recovery flows.
- `src/main.cpp` — CLI, thread lifecycle, health evaluation, and supervisor loop.

## Build on the QNX SDP 8.0 host

1. Source the QNX SDP environment using the same setup used for the existing v1.0 build.
2. Confirm `guest_shm.h` is available in the QNX Hypervisor shared-memory demo directory.
3. Build:

   ```sh
   chmod +x build.sh
   ./build.sh
   ```

`QNX_CXX`, `QNX_VARIANT`, and `BSP_SHMEM_DIR` can be overridden through the environment. The default BSP path matches the original build script, but setting `BSP_SHMEM_DIR` is recommended on another development machine.

## Command-line interface

The existing options are retained:

```sh
./build/host_supervisor --help
./build/host_supervisor --config /var/guests/supervisor.json
./build/host_supervisor --config /var/guests/supervisor.json --test-shutdown
./build/host_supervisor --config /var/guests/supervisor.json --shutdown-agl
./build/host_supervisor --config /var/guests/supervisor.json --restart-agl
```

Only one one-shot operation may be selected at a time.

## Safety behaviour retained

- The supervisor does not start AGL solely because it is STOPPED at supervisor startup.
- Stopped-guest recovery requires a positively observed RUNNING-to-STOPPED transition, expiry of the configured cooldown, AGL still confirmed STOPPED, and QNX ADAS confirmed RUNNING.
- Running-but-unhealthy AGL recovery remains a separate path and requests authenticated graceful shutdown; it does not forcibly terminate QVM.
- AGL launch uses a detached session and redirects stdin/stdout/stderr to `/dev/null`, so guest console output does not take over the supervisor terminal.
- QNX ADAS is monitored and safety-checked, never restarted by this supervisor.
- TCP and shared-memory report formats are unchanged. The shared-memory attach call continues to pass `chid` (not `coid`) and retains the existing pulse code, slot format, and mapping checks.
- Existing restart state/lock file defaults are retained to avoid silently resetting persisted cooldown protection during an upgrade.

## Validation status

The source package was generated from the supplied source. It has **not** been compiled or executed against QNX SDP 8.0 in this environment. Build and runtime validation must be completed on the QNX development host before deploying this release.

Recommended target-side regression checks:

1. Build with the project's QNX SDP 8.0 environment and verify `--help`.
2. Start with the TCP configuration and confirm AGL heartbeat and QNX TCP status reception.
3. Start with the shared-memory configuration and confirm attach, notification, and cockpit status reception.
4. Verify `--test-shutdown` and graceful `--shutdown-agl` behaviour.
5. Manually stop AGL while QNX ADAS remains running; verify the configured cooldown and one recovery attempt.
6. Simulate running-but-unhealthy AGL; verify graceful shutdown and relaunch.
7. Confirm the AGL QVM remains detached from the supervisor terminal and QNX ADAS remains running throughout.

## Upgrade note

Back up the existing executable, configuration, restart state file, and lock file before deployment. Do not delete or rename the persisted restart state/lock files as part of this source refactor.
