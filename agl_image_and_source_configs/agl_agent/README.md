# AGL Heartbeat Agent

The AGL Heartbeat Agent runs inside the AGL guest. It provides the communication endpoint used by the QNX Host Supervisor to monitor agent availability and request a controlled Digital Cockpit restart. It also supports an optional, authenticated AGL guest shutdown operation.

The implementation is `agl_agent.py` (v1.0). It uses Python 3 and the Python standard library; no third-party Python packages are required.

## Files

| File | Purpose |
|---|---|
| `agl_agent.py` | Heartbeat client and restricted TCP command server. |
| `agent.json` | Runtime configuration, including the Host Supervisor address and shared authentication token. |
| `agl-agent.service` | systemd unit that starts the agent at boot and restarts it if it exits. |

## Runtime architecture

The agent has two independent TCP paths:

1. **Heartbeat client (AGL guest → QNX Host Supervisor):** periodically opens a TCP connection to the Host Supervisor, sends an `AGL_HEARTBEAT` JSON message and reads the response.
2. **Command server (QNX Host Supervisor → AGL guest):** listens for authenticated commands and executes only the operations explicitly allowed by the agent.

The heartbeat indicates the state of the **agent**, not the health of the Flutter Digital Cockpit. The Host Supervisor evaluates the agent heartbeat separately from the cockpit connection status reported by the QNX ADAS server.

## Heartbeat protocol

The agent sends one newline-terminated JSON object per TCP connection to `host_ip:heartbeat_port`:

```json
{
  "type": "AGL_HEARTBEAT",
  "token": "<AUTH_TOKEN>",
  "agent_state": "RUNNING"
}
```

The agent sends `RUNNING` during normal operation. When it receives `SIGTERM` or `SIGINT`, it stops its loop and makes a final best-effort attempt to send a heartbeat with `agent_state` set to `STOPPING`.

The Host Supervisor validates the message type, token and state, updates its heartbeat state and replies with an acknowledgement. A failed connection or transmission is logged and the agent retries after the configured retry interval.

## Command protocol

The agent listens on `command_bind_ip:command_port`. Each request is a newline-terminated JSON object on a TCP connection. The shared authentication token must match the token used by the Host Supervisor.

### Restart the Digital Cockpit

The supported restart request uses `type: AGL_COMMAND` (the agent also accepts `COMMAND`) and the allow-listed command `RESTART_COCKPIT`:

```json
{
  "type": "AGL_COMMAND",
  "token": "<AUTH_TOKEN>",
  "command": "RESTART_COCKPIT",
  "request_id": "cockpit-restart-example"
}
```

The agent runs the fixed command:

```bash
/usr/bin/systemctl restart adas_digital_cockpit.service
```

The service name is hardcoded in `agl_agent.py`; it is not supplied by the network request. The process is invoked without a shell and with a 30s timeout. A successful `systemctl` invocation returns `ACCEPTED`; failures, timeouts, invalid messages and authentication failures return an appropriate response status.

`ACCEPTED` means the restart command was accepted by systemd. The Host Supervisor separately checks whether the Digital Cockpit returns to its healthy/ONLINE state.

### Optional AGL guest shutdown

The agent also supports a separate message type, `SHUTDOWN_AGL`:

```json
{
  "type": "SHUTDOWN_AGL",
  "token": "<AUTH_TOKEN>",
  "request_id": "agl-shutdown-example",
  "mode": "SIMULATE"
}
```

Two modes are supported:

- `SIMULATE`: reports `SIMULATED`; no shutdown is performed.
- `EXECUTE`: schedules a graceful guest poweroff only when `allow_guest_shutdown` is enabled in `agent.json`. The agent runs `/usr/bin/systemctl poweroff` after the configured delay, clamped by the code to the range of 1 – 15 secs.

Guest shutdown is a powerful operation. Keep `allow_guest_shutdown` set to `false` unless controlled guest shutdown is required for the intended test or deployment. The supplied `agent.json` currently sets it to `true`; change this deliberately before deployment.

Unknown commands are rejected. Requests are limited to 4096 bytes and the request ID is limited to 128 characters in the response.

## Configuration

The default configuration path in the Python program is `/etc/agl-agent/agent.json`. The supplied systemd unit passes this path explicitly.

Required keys:

| Key | Description |
|---|---|
| `host_ip` | IP address of the QNX Hypervisor host running the Host Supervisor heartbeat listener. The supplied configuration uses `192.168.1.5`. |
| `heartbeat_port` | Host Supervisor heartbeat TCP port. The supplied configuration uses `46000`. |
| `auth_token` | Shared authentication token. It must exactly match the `agl_token` configured for the Host Supervisor. |

Optional keys and defaults applied by `agl_agent.py` when omitted:

| Key | Default | Description |
|---|---:|---|
| `heartbeat_interval_seconds` | `2` | Delay between successful heartbeat transmissions. |
| `connect_timeout_seconds` | `2` | TCP connect and heartbeat response timeout. |
| `retry_interval_seconds` | `2` | Delay before retrying a failed heartbeat transmission. |
| `command_port` | `46001` | TCP port used by the command server. |
| `command_bind_ip` | `0.0.0.0` | Local address used by the command listener; this listens on all IPv4 interfaces. |
| `command_socket_timeout_seconds` | `3` | Timeout for an accepted command connection. |
| `allow_guest_shutdown` | `false` | Enables `SHUTDOWN_AGL` with `mode: EXECUTE` when set to `true`. |
| `shutdown_delay_seconds` | `2` | Requested delay before graceful guest poweroff; code clamps it to 1 – 15 secs. |

The supplied `agent.json` sets a 2s heartbeat interval, 2s connect timeout, 2s retry interval, enables guest shutdown and sets a 2s shutdown delay. It omits `command_port` and `command_bind_ip`, so the Python defaults (`46001` and `0.0.0.0`) apply.

### Authentication and network security

- Use a strong, unique token and configure the **same value** in the AGL agent's `auth_token` and the Host Supervisor's `agl_token` setting.
- Do not commit a real authentication token to a public repository. Keep deployment credentials out of source control and restrict permissions on `agent.json`.
- The implementation uses plain TCP; it does not provide TLS encryption. The token is sent in the JSON payload. Keep this traffic on the trusted guest/host network and use firewall rules or network isolation to restrict access to the command port (normally TCP `46001`) to the QNX Host Supervisor.
- The command listener defaults to `0.0.0.0`, so it is reachable on every IPv4 interface unless the bind address or network firewall restricts it.
- The service runs as root because it invokes `systemctl` to restart the cockpit service and when enabled, power off the guest. Do not expose the command port to untrusted networks.

## Installation on the AGL guest

The provided `agl-agent.service` expects the following target paths:

- Python script: `/opt/agl-agent/agl_agent.py`
- Configuration: `/etc/agl-agent/agent.json`
- systemd unit: `/etc/systemd/system/agl-agent.service`

First, transfer the three supplied files from the Ubuntu development machine to the AGL guest's root home directory. Run this command on the development machine, from the directory containing `agl_agent.py`, `agent.json` and `agl-agent.service`:

```bash
scp agl_agent.py agent.json agl-agent.service root@<AGL_GUEST_IP>:/root/
```

Replace `<AGL_GUEST_IP>` with the IP address assigned to the AGL guest. The files will be copied to `/root/` on the guest.

Next, connect to the AGL guest as `root` (or continue in the existing root login session). From the AGL guest, install the files into the locations expected by the systemd service:

```bash
cd /root
install -d -m 0755 /opt/agl-agent /etc/agl-agent
install -m 0755 agl_agent.py /opt/agl-agent/agl_agent.py
install -m 0600 agent.json /etc/agl-agent/agent.json
install -m 0644 agl-agent.service /etc/systemd/system/agl-agent.service
```

These commands are intended to be run in the AGL guest's root shell, so `sudo` is not required. The original copies in `/root/` can be retained for reference or removed after verifying the installation.

Before starting the service, edit `/etc/agl-agent/agent.json` and verify:

1. `host_ip` is the reachable IP address of the QNX Hypervisor host.
2. `heartbeat_port` matches the Host Supervisor heartbeat listener port.
3. `auth_token` matches the Host Supervisor's `agl_token` exactly.
4. `allow_guest_shutdown` is disabled unless guest shutdown is intentionally required.

Then load and enable the service:

```bash
systemctl daemon-reload
systemctl enable --now agl-agent.service
```

## Service operation and diagnostics

Check service state:

```bash
systemctl status agl-agent.service
systemctl is-enabled agl-agent.service
systemctl is-active agl-agent.service
```

View logs from the current boot:

```bash
journalctl -u agl-agent.service -b --no-pager
```

Follow logs live:

```bash
journalctl -u agl-agent.service -f
```

Restart or stop the agent manually:

```bash
systemctl restart agl-agent.service
systemctl stop agl-agent.service
```

The service unit uses `Restart=always` and `RestartSec=2`, so systemd automatically restarts the agent after it exits. It starts after `network-online.target` and runs as `root`. The Python program handles `SIGTERM` and `SIGINT` and attempts to send a final `STOPPING` heartbeat when stopping normally.

## Troubleshooting

| Symptom | Checks |
|---|---|
| Heartbeat transmission fails | Check `host_ip`, `heartbeat_port`, guest-to-host routing, host listener binding, firewall rules and whether the Host Supervisor is running. |
| Host Supervisor rejects heartbeat | Confirm `auth_token` in `agent.json` exactly matches the Host Supervisor's `agl_token`; verify the heartbeat message is reaching the configured listener. |
| Command listener does not start | Check whether TCP port `46001` (or configured `command_port`) is already in use and whether the configured bind address exists on the guest. Inspect `journalctl`. |
| Cockpit restart fails | Confirm `adas_digital_cockpit.service` is installed under that exact name and that `/usr/bin/systemctl` is present. Check `systemctl status adas_digital_cockpit.service` and its journal. |
| Guest shutdown is rejected | Confirm the request uses `type: SHUTDOWN_AGL`, a valid token, `mode: EXECUTE` and `allow_guest_shutdown: true`. |

## Implementation notes

- The heartbeat client and command server run independently; the command server is started in a background thread.
- Heartbeats use a new TCP connection for each transmission.
- The command server processes accepted command connections serially.
- Only the fixed cockpit service name and the explicitly implemented guest poweroff operation can be executed; arbitrary shell commands are not accepted.
- The heartbeat is an agent-liveness signal. It does not replace the ADAS server's separate cockpit connection-status reporting.
