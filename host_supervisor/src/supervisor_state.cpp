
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

#include "supervisor.hpp"

std::atomic<bool> running(true);
std::mutex state_mutex;
std::mutex log_mutex;
bool hb_seen = false; 
bool agl_online = false; 
bool cockpit_known = false; 
bool cockpit_online = false;
bool recovery_requested = false;
bool cockpit_status_log_known = false; 
bool cockpit_status_log_online = false;
bool cockpit_restart_attempted = false;
unsigned long cockpit_restart_request_seq = 0;
unsigned long shutdown_request_seq = 0;
time_t last_hb = 0; 
time_t last_cockpit = 0; 
time_t cockpit_recovery_due = 0;
std::string recovery_reason;
std::atomic<int> qnx_shm_stop_coid(-1);
