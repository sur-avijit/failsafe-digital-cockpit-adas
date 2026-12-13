#!/usr/bin/env python3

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


"""AGL Agent v1.0: heartbeat client + authenticated restricted command server.

Supported commands:
  RESTART_COCKPIT - restart the allow-listed systemd service.
  SHUTDOWN_AGL    - optional authenticated graceful guest shutdown (disabled by default).

Protocol: one JSON object followed by newline per TCP connection.
"""

import json
import logging
import signal
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

DEFAULT_CONFIG = "/etc/agl-agent/agent.json"
COCKPIT_SERVICE = "adas_digital_cockpit.service"
RUNNING = True


def load_config(path):
    with open(path, "r", encoding="utf-8") as f:
        cfg = json.load(f)
    required = ("host_ip", "heartbeat_port", "auth_token")
    for key in required:
        if not cfg.get(key):
            raise ValueError(f"Missing required config key: {key}")
    cfg.setdefault("heartbeat_interval_seconds", 2)
    cfg.setdefault("connect_timeout_seconds", 2)
    cfg.setdefault("retry_interval_seconds", 2)
    cfg.setdefault("command_port", 46001)
    cfg.setdefault("command_bind_ip", "0.0.0.0")
    cfg.setdefault("command_socket_timeout_seconds", 3)
    cfg.setdefault("allow_guest_shutdown", False)
    cfg.setdefault("shutdown_delay_seconds", 2)
    return cfg


def send_message(cfg, state):
    msg = {"type": "AGL_HEARTBEAT", "token": cfg["auth_token"], "agent_state": state}
    payload = (json.dumps(msg, separators=(",", ":")) + "\n").encode("utf-8")
    with socket.create_connection((cfg["host_ip"], int(cfg["heartbeat_port"])),
                                 timeout=float(cfg["connect_timeout_seconds"])) as sock:
        sock.settimeout(float(cfg["connect_timeout_seconds"]))
        sock.sendall(payload)
        try:
            response = sock.recv(256)
            if response:
                logging.debug("Supervisor response: %s", response.decode("utf-8", "replace").strip())
        except socket.timeout:
            pass


def recv_line(conn, max_bytes=4096):
    data = bytearray()
    while len(data) < max_bytes:
        chunk = conn.recv(1)
        if not chunk:
            break
        if chunk == b"\n":
            break
        data.extend(chunk)
    if len(data) >= max_bytes:
        raise ValueError("Request too large")
    return data.decode("utf-8").strip()


def send_response(conn, response):
    conn.sendall((json.dumps(response, separators=(",", ":")) + "\n").encode("utf-8"))


def process_command(cfg, request):
    request_id = str(request.get("request_id", ""))[:128]
    if request.get("token") != cfg["auth_token"]:
        return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                "status": "REJECTED", "message": "Authentication failed"}

    command = request.get("command")
    if request.get("type") == "SHUTDOWN_AGL":
        mode = request.get("mode")
        if mode == "SIMULATE":
            logging.warning("Received SHUTDOWN_AGL SIMULATE request; no shutdown performed")
            return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                    "status": "SIMULATED", "message": "No shutdown performed"}
        if mode != "EXECUTE":
            return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                    "status": "REJECTED", "message": "Invalid shutdown mode"}
        if not cfg.get("allow_guest_shutdown", False):
            logging.warning("SHUTDOWN_AGL rejected: allow_guest_shutdown is disabled")
            return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                    "status": "REJECTED", "message": "Guest shutdown is disabled in agent configuration"}
        logging.warning("Authenticated SHUTDOWN_AGL request accepted (request_id=%s)", request_id)
        delay = max(1.0, min(float(cfg.get("shutdown_delay_seconds", 2)), 15.0))
        def delayed_poweroff():
            time.sleep(delay)
            logging.warning("Executing graceful AGL guest poweroff")
            try:
                result = subprocess.run(["/usr/bin/systemctl", "poweroff"],
                                       capture_output=True, text=True, timeout=20, check=False)
                if result.returncode != 0:
                    logging.error("systemctl poweroff returned rc=%d: %s", result.returncode,
                                  (result.stderr or result.stdout or "no output")[:300])
            except subprocess.TimeoutExpired:
                logging.error("systemctl poweroff timed out")
            except OSError as exc:
                logging.error("Could not execute systemctl poweroff: %s", exc)
        threading.Thread(target=delayed_poweroff, name="agl-poweroff", daemon=True).start()
        return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                "status": "ACCEPTED", "message": "Graceful guest shutdown scheduled"}

    if request.get("type") not in ("AGL_COMMAND", "COMMAND"):
        return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                "status": "REJECTED", "message": "Unsupported message type"}

    if command == "RESTART_COCKPIT":
        logging.info("Authenticated command received: RESTART_COCKPIT (request_id=%s)", request_id)
        try:
            # No shell and no command arguments from the network. Service name is fixed.
            result = subprocess.run(["/usr/bin/systemctl", "restart", COCKPIT_SERVICE],
                                   capture_output=True, text=True, timeout=30, check=False)
            if result.returncode == 0:
                logging.info("Cockpit restart command completed successfully")
                return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                        "status": "ACCEPTED", "message": "Cockpit restart initiated"}
            err = (result.stderr or result.stdout or "systemctl returned non-zero status")[:400]
            logging.error("Cockpit restart failed (rc=%d): %s", result.returncode, err)
            return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                    "status": "FAILED", "message": "systemctl restart failed"}
        except subprocess.TimeoutExpired:
            logging.error("Cockpit restart command timed out")
            return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                    "status": "TIMEOUT", "message": "Restart command timed out"}
        except OSError as exc:
            logging.error("Could not execute systemctl: %s", exc)
            return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
                    "status": "FAILED", "message": "Could not execute systemctl"}

    return {"type": "AGL_COMMAND_RESPONSE", "request_id": request_id,
            "status": "REJECTED", "message": "Command not allow-listed"}


def command_server(cfg):
    bind_ip = cfg["command_bind_ip"]
    port = int(cfg["command_port"])
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        server.bind((bind_ip, port))
        server.listen(8)
        server.settimeout(1.0)
        logging.info("Command listener started on %s:%d", bind_ip, port)
    except OSError as exc:
        logging.error("Could not start command listener on %s:%d: %s", bind_ip, port, exc)
        server.close()
        return

    while RUNNING:
        try:
            conn, addr = server.accept()
        except socket.timeout:
            continue
        except OSError:
            if RUNNING:
                logging.warning("Command listener accept failed")
            break
        with conn:
            conn.settimeout(float(cfg["command_socket_timeout_seconds"]))
            try:
                raw = recv_line(conn)
                if not raw:
                    continue
                request = json.loads(raw)
                if not isinstance(request, dict):
                    raise ValueError("JSON request must be an object")
                response = process_command(cfg, request)
                send_response(conn, response)
                logging.info("Command client %s:%s: %s", addr[0], addr[1], response.get("status"))
            except (OSError, ValueError, json.JSONDecodeError) as exc:
                logging.warning("Invalid command request from %s: %s", addr[0], exc)
                try:
                    send_response(conn, {"type": "AGL_COMMAND_RESPONSE", "status": "REJECTED",
                                        "message": "Invalid request"})
                except OSError:
                    pass
    server.close()
    logging.info("Command listener stopped")


def handle_signal(signum, _frame):
    global RUNNING
    logging.info("Received signal %s; stopping agent", signum)
    RUNNING = False


def main():
    config_path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_CONFIG
    logging.basicConfig(level=logging.INFO,
                        format="[%(asctime)s] [AGL-AGENT] %(levelname)s: %(message)s",
                        datefmt="%Y-%m-%d %H:%M:%S")
    cfg = load_config(config_path)
    signal.signal(signal.SIGTERM, handle_signal)
    signal.signal(signal.SIGINT, handle_signal)

    cmd_thread = threading.Thread(target=command_server, args=(cfg,), name="command-server", daemon=True)
    cmd_thread.start()

    logging.info("AGL Agent v1.0 starting; heartbeat target %s:%s",
                 cfg["host_ip"], cfg["heartbeat_port"])
    logging.info("Command listener: %s:%s; allowed commands: RESTART_COCKPIT, SHUTDOWN_AGL (shutdown enabled=%s)",
                 cfg["command_bind_ip"], cfg["command_port"], cfg.get("allow_guest_shutdown", False))
    logging.info("Cockpit systemd service: %s", COCKPIT_SERVICE)

    while RUNNING:
        try:
            send_message(cfg, "RUNNING")
            logging.info("Heartbeat sent: RUNNING")
            wait_until = time.monotonic() + float(cfg["heartbeat_interval_seconds"])
        except (OSError, ValueError) as exc:
            logging.warning("Heartbeat transmission failed: %s", exc)
            wait_until = time.monotonic() + float(cfg["retry_interval_seconds"])
        while RUNNING and time.monotonic() < wait_until:
            time.sleep(min(0.2, wait_until - time.monotonic()))

    try:
        send_message(cfg, "STOPPING")
        logging.info("Heartbeat sent: STOPPING")
    except OSError as exc:
        logging.warning("Could not send STOPPING heartbeat: %s", exc)
    cmd_thread.join(timeout=2)
    logging.info("AGL Agent stopped")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        logging.error("Fatal startup error: %s", exc)
        sys.exit(1)
