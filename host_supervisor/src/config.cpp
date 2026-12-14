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

std::string read_file(const std::string& path) {
    std::ifstream f(path.c_str());
    if (!f) return "";
    std::ostringstream s; s << f.rdbuf(); 
    return s.str();
}

std::string strval(const std::string& s, 
                   const std::string& key, 
                   const std::string& def) {
    
    std::string n = "\""+key+"\""; 
    size_t p = s.find(n);
    
    if(p == std::string::npos || (p=s.find(':',p+n.size())) == std::string::npos) {
       return def;
    }
    p = s.find('"',p+1); 
    if(p == std::string::npos) { return def; }
     
    size_t e = s.find('"',p+1); 
    if(e == std::string::npos) { return def; }
    return s.substr(p+1,e-p-1);
}

int intval(const std::string& s, 
           const std::string& key, 
           int def) {
   
    std::string n="\""+key+"\""; 
    size_t p=s.find(n);
    
    if(p == std::string::npos || (p=s.find(':',p+n.size())) == std::string::npos) {
       return def;
    }
    return std::atoi(s.c_str()+p+1);
}

bool load_config(const std::string& path, 
                 Config& c) {

    std::string s = read_file(path);
    if(s.empty()) { 
      std::cerr<<"Cannot read config: "<<path<<"\n"; 
      return false; 
    }
    
    c.host_ip = strval(s,"host_ip","192.168.1.5");
    c.hb_port = intval(s,"agl_heartbeat_port",46000);
    c.qnx_transport = strval(s,"transport","tcp");
    c.qnx_tcp_bind_ip = strval(s,"bind_ip","192.168.1.5");
    c.qnx_shm_name = strval(s,"shared_memory_name","shmem_adas");
    c.qnx_shm_pages = static_cast<unsigned>(intval(s,"shared_memory_pages",GUEST_SHM_MAX_CLIENTS));
    c.qnx_port = intval(s,"port",46002);
    c.agl_ip = strval(s,"agl_agent_ip","192.168.1.50");
    c.agl_cmd_port = intval(s,"agl_command_port",46001);
    c.agl_token = strval(s,"agl_auth_token","");
    c.qnx_token = strval(s,"qnx_auth_token","");
    c.stale_sec = intval(s,"heartbeat_stale_seconds",6);
    c.socket_timeout = intval(s,"socket_timeout_seconds",3);
    c.backlog = intval(s,"listen_backlog",8);
    c.log_file = strval(s,"log_file","/var/log/host_supervisor.log");
    c.agl_qvm_config = strval(s,"agl_qvm_config","/var/guests/agl_rdp_arm64_vm/agl_guest.qvmconf");
    c.qnx_qvm_config = strval(s,"qnx_qvm_config","/var/guests/qnx8_arm64_vm/qnx8_arm64_guest.qvmconf");
    c.qvm_monitor_interval = intval(s,"qvm_monitor_interval_seconds",2);
    c.cockpit_recovery_grace_sec = intval(s,"cockpit_recovery_grace_period_seconds",5);
    c.shutdown_timeout_sec = intval(s,"agl_shutdown_timeout_seconds",30);
    c.startup_timeout_sec = intval(s,"agl_startup_timeout_seconds",90);
    c.restart_cooldown_sec = intval(s,"agl_restart_cooldown_seconds",300);
    c.cockpit_status_stale_sec = intval(s,"cockpit_status_stale_seconds",10);
    c.combined_failure_grace_sec = intval(s,"agl_combined_failure_grace_seconds",c.restart_cooldown_sec);
    c.restart_state_file = strval(s,"agl_restart_state_file","/var/guests/host_supervisor_v0_8_restart.state");
    c.restart_lock_file = strval(s,"agl_restart_lock_file","/var/guests/host_supervisor_v0_8_restart.lock");
    
    if(c.qnx_transport != "tcp" && c.qnx_transport != "shared_memory") {
        std::cerr<<"Invalid qnx_guest_communication.transport; use tcp or shared_memory.\n";
        return false;
    }
    if(c.qnx_transport == "shared_memory" &&
       (c.qnx_shm_name.empty() || c.qnx_shm_name.size() >= 32 ||
        c.qnx_shm_pages == 0 || c.qnx_shm_pages > 256)) {
        std::cerr<<"Invalid shared-memory name/pages (name must be 1-31 chars; pages 1-256).\n";
        return false;
    }
    if(c.hb_port<1||c.hb_port>65535||c.qnx_port<1||c.qnx_port>65535||
       c.agl_cmd_port<1||c.agl_cmd_port>65535||c.stale_sec<2||c.socket_timeout<1||c.cockpit_recovery_grace_sec<0||
       c.agl_token.size()<16||c.qnx_token.size()<16||c.qnx_token.size()>127||
       c.shutdown_timeout_sec<5||c.shutdown_timeout_sec>300||
       c.startup_timeout_sec<10||c.startup_timeout_sec>600||
       c.restart_cooldown_sec<0||c.restart_cooldown_sec>86400||
       c.cockpit_status_stale_sec<2||c.cockpit_status_stale_sec>300||
       c.combined_failure_grace_sec<1||c.combined_failure_grace_sec>86400||
       c.restart_state_file.empty()||c.restart_lock_file.empty()||
       c.agl_token.find("CHANGE_ME")==0||c.qnx_token.find("CHANGE_ME")==0) {
        std::cerr<<"Invalid configuration: check ports, timeouts and unique auth tokens (>=16 chars).\n";
        return false;
    }
    return true;
}

