/*
 * Copyright 2026 Avijit Sur
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0.
 * You may not use this file except in compliance with the License.
 * You may obtain a copy of the License at:
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 */

#ifndef QNX_HOST_SUPERVISOR_V12_HPP
#define QNX_HOST_SUPERVISOR_V12_HPP

#ifndef _QNX_SOURCE
#define _QNX_SOURCE 1
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/neutrino.h>
#include <sys/types.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <atomic>
#include <vector>

#include "guest_shm.h"

#define GUEST_SHM_PAGE_SIZE          0x1000U
#define GUEST_SHM_SLOT_BYTES            256U
#define GUEST_SHM_PULSE_CODE_NOTIFY        0
#define GUEST_SHM_STATUS_PREFIX      "COCKPIT_STATUS"
#define GUEST_SHM_STATUS_SEPARATOR        '|'

static constexpr int PULSE_CODE_QNX_SHM_NOTIFY = GUEST_SHM_PULSE_CODE_NOTIFY;
static constexpr int PULSE_CODE_QNX_SHM_STOP = _PULSE_CODE_MINAVAIL + 21;
static constexpr size_t QNX_SHM_SLOT_BYTES = GUEST_SHM_SLOT_BYTES;

struct Config {
    std::string host_ip; 
    std::string agl_ip;
    std::string agl_token; 
    std::string qnx_token; 
    std::string log_file;
    std::string qnx_transport; 
    std::string qnx_tcp_bind_ip; 
    std::string qnx_shm_name;
    std::string agl_qvm_config; 
    std::string qnx_qvm_config;
    int hb_port; 
    int qnx_port; 
    int agl_cmd_port;
    int stale_sec; 
    int socket_timeout;
    int backlog;
    int qvm_monitor_interval;
    int cockpit_recovery_grace_sec;
    int shutdown_timeout_sec;
    int startup_timeout_sec;
    int restart_cooldown_sec;
    int cockpit_status_stale_sec; 
    int combined_failure_grace_sec;
    unsigned qnx_shm_pages;
    std::string restart_state_file;
    std::string restart_lock_file;
};

struct VmProcessState {
    bool found;
    bool query_ok;
    int  pid;
};

extern std::atomic<bool> running;
extern std::mutex state_mutex;
extern std::mutex log_mutex;
extern bool hb_seen; 
extern bool agl_online; 
extern bool cockpit_known; 
extern bool cockpit_online;
extern bool recovery_requested;
extern bool cockpit_status_log_known; 
extern bool cockpit_status_log_online;
extern bool cockpit_restart_attempted;

extern unsigned long cockpit_restart_request_seq;
extern unsigned long shutdown_request_seq;

extern time_t last_hb;
extern time_t last_cockpit; 
extern time_t cockpit_recovery_due;

extern std::string recovery_reason;
extern std::atomic<int> qnx_shm_stop_coid;

void on_signal(int);
bool set_close_on_exec(int);
int socket_cloexec();
std::string read_file(const std::string&);
std::string strval(const std::string&, const std::string&, const std::string&);
int intval(const std::string&, const std::string&, int);
bool load_config(const std::string&, Config&);
void logline(const std::string&, const std::string&, const Config* = NULL);
size_t value_pos(const std::string&, const std::string&);
std::string field(const std::string&, const std::string&);
bool auth_equal(const std::string&, const std::string&);
bool recv_line(int, std::string&);
bool send_text(int, const std::string&);
int listener(const Config&, int);
void heartbeat_server(const Config&);
bool send_restart_cockpit(const Config&);
bool send_shutdown_agl(const Config&);
void record_cockpit_status(const Config&, const std::string&, const char*);
void qnx_report_server(const Config&);
bool parse_shm_status_record(const char*, const std::string&, std::string&);
void qnx_shared_memory_server(const Config&);
void run_qnx_guest_transport(const Config&);
void stop_qnx_shared_memory_transport();
VmProcessState find_qvm_process(const std::string&);
void qvm_monitor(const Config&);
bool shutdown_agl_command(const Config&);
bool wait_for_heartbeat(const Config&, int);
bool wait_for_cockpit_online(const Config&, int);
bool wait_for_qvm_state(const std::string&, bool, int, int* = NULL);
bool launch_agl_qvm(const Config&);
double monotonic_seconds();
int acquire_restart_lock(const Config&);
bool check_and_record_cooldown(const Config&);
bool verify_adas_running(const Config&, const std::string&);
bool restart_agl_command(const Config&);
bool automatic_restart_agl(const Config&);
bool automatic_start_stopped_agl(const Config&);
bool test_shutdown(const Config&);

#endif
