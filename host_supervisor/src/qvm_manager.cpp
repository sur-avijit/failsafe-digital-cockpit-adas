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

VmProcessState find_qvm_process(const std::string& config_path) {
    
    VmProcessState result; 
    result.found = false; 
    result.query_ok = false; 
    result.pid = -1;
    FILE* pipe = popen("pidin ar 2>/dev/null","r");
    
    if(!pipe) return result;
    result.query_ok = true;
    char line[1024];
    
    while(fgets(line,sizeof(line),pipe)) {
        std::string text(line);
        if(text.find("qvm") == std::string::npos || text.find(config_path)==std::string::npos) continue;
        std::istringstream iss(text); std::string pid_token, command;
        if(!(iss>>pid_token>>command)) continue;
        char* end = NULL; 
        long pid = strtol(pid_token.c_str(),&end,10);
        
        if(end && *end == '\0' && pid > 0 && command == "qvm") {
            result.found = true; 
            result.pid = (int)pid; 
            break;
        }
    }
    pclose(pipe); 
    return result;
}

void qvm_monitor(const Config& c) {

    bool agl_prev_known = false; 
    bool agl_prev_running = false;
    int agl_prev_pid = -1;
    bool qnx_prev_known = false; 
    bool qnx_prev_running = false;
    int qnx_prev_pid = -1;
    bool absence_with_qnx_logged = false;
    
    logline("INFO","QVM Monitor initialized (state observation only; lifecycle recovery is coordinated by main supervisor)",&c);
    
    while(running) {
    
        VmProcessState agl = find_qvm_process(c.agl_qvm_config);
        VmProcessState qnx = find_qvm_process(c.qnx_qvm_config);
        if(!agl_prev_known || agl.found!=agl_prev_running || (agl.found && agl.pid!=agl_prev_pid)) {
            if(agl.found) logline("INFO","AGL QVM state: RUNNING (PID: "+std::to_string(agl.pid)+") config="+c.agl_qvm_config,&c);
            else logline("WARN","AGL QVM state changed to STOPPED / NOT DETECTED config="+c.agl_qvm_config,&c);
            agl_prev_known = true; 
            agl_prev_running = agl.found; 
            agl_prev_pid = agl.pid;
        }
        if(!qnx_prev_known || qnx.found!=qnx_prev_running || (qnx.found && qnx.pid!=qnx_prev_pid)) {
            if(qnx.found){ 
              logline("INFO","QNX ADAS QVM state: RUNNING (PID: "+std::to_string(qnx.pid)+") config="+c.qnx_qvm_config,&c);
            }
            else logline("ERROR","QNX ADAS QVM state changed to STOPPED / NOT DETECTED config="+c.qnx_qvm_config,&c);
            qnx_prev_known = true; 
            qnx_prev_running = qnx.found; 
            qnx_prev_pid = qnx.pid;
        }
        if(!agl.found && qnx.found && !absence_with_qnx_logged) {
            logline("WARN","AGL QVM is STOPPED while QNX ADAS QVM remains RUNNING; awaiting shutdown-transition recovery evaluation",
        &c);
            absence_with_qnx_logged = true;
        } 
        else if(agl.found || !qnx.found) {
            absence_with_qnx_logged = false;
        }
        for(int i=0;i<c.qvm_monitor_interval && running;++i) sleep(1);
    }
    logline("INFO","QVM Monitor stopped",&c);
}

