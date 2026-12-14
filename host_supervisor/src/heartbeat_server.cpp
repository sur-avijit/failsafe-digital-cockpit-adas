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

void heartbeat_server(const Config& c) {

    int srv = listener(c,c.hb_port);
    if(srv < 0) { 
        logline("ERROR","Cannot bind AGL heartbeat port "+std::to_string(c.hb_port),&c); 
        running = false; 
        return; 
    }
    logline("INFO","AGL heartbeat listener: "+c.host_ip+":"+std::to_string(c.hb_port),&c);
    
    while(running) {
    
        fd_set set; 
        FD_ZERO(&set); 
        FD_SET(srv,&set); 
        timeval tv = {1, 0};
        if(select(srv+1, &set, NULL, NULL, &tv) <= 0) { continue; }
        int fd = accept(srv,NULL,NULL); 
        if(fd < 0) { continue; }
        
        if(!set_close_on_exec(fd)) {
            logline("ERROR","Could not set close-on-exec on accepted AGL heartbeat socket: "+std::string(strerror(errno)),&c);
            close(fd);
            continue;
        }
        timeval to = {c.socket_timeout,0}; 
        setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&to,sizeof(to));
        std::string m; 
        if(recv_line(fd,m)) {
            std::string type = field(m,"type"); 
            std::string token = field(m,"token"); 
            std::string state = field(m,"agent_state");
            
            if(type == "AGL_HEARTBEAT" && auth_equal(token,c.agl_token) && (state == "RUNNING" || state == "STOPPING")) {
                { 
                 std::lock_guard<std::mutex> l(state_mutex); 
                 hb_seen = true; 
                 agl_online = (state=="RUNNING"); 
                 last_hb = time(NULL); 
                }
                send_text(fd,"{\"type\":\"ACK\",\"status\":\"OK\"}\n");
            } 
            else { logline("WARN","Rejected invalid AGL heartbeat",&c); 
                send_text(fd,"{\"type\":\"ERROR\",\"status\":\"REJECTED\"}\n"); 
            }
        }
        close(fd);
    }
    close(srv);
}


bool send_restart_cockpit(const Config& c) {

    int fd = socket_cloexec();
    if(fd < 0) { 
      logline("ERROR","Cannot create socket for RESTART_COCKPIT command",&c); 
      return false; 
    }

    timeval to = {c.socket_timeout,0};
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&to,sizeof(to));
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&to,sizeof(to));
    sockaddr_in a; 
    memset(&a,0,sizeof(a)); 
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)c.agl_cmd_port);
    if(inet_aton(c.agl_ip.c_str(),&a.sin_addr)==0 || connect(fd,(sockaddr*)&a,sizeof(a))<0) {
        logline("WARN","Could not connect to AGL Agent for RESTART_COCKPIT",&c); 
        close(fd); 
        return false;
    }
    
    unsigned long seq;
    { std::lock_guard<std::mutex> l(state_mutex); seq=++cockpit_restart_request_seq; }
    std::string request_id = "cockpit-restart-"+std::to_string((long long)time(NULL))+"-"+std::to_string(seq);
    std::string req = "{\"type\":\"AGL_COMMAND\",\"token\":\""+c.agl_token+"\",\"command\":\"RESTART_COCKPIT\",\"request_id\":\""+request_id+"\"}\n";
    std::string response;
    bool ok = send_text(fd,req)&&recv_line(fd,response);
    close(fd);
    if(!ok) { 
      logline("WARN","No response from AGL Agent to RESTART_COCKPIT request (request_id="+request_id+")",&c); 
      return false; 
    }
    std::string status = field(response,"status");
    if(status == "ACCEPTED") {
        logline("INFO","AGL Agent accepted RESTART_COCKPIT (request_id="+request_id+")",&c);
        logline("INFO","AGL Agent response: "+response,&c);
        return true;
    }
    logline("WARN","AGL Agent rejected/failed RESTART_COCKPIT; response: "+response,&c);
    return false;
}

bool send_shutdown_agl(const Config& c) {
    
    int fd = socket_cloexec();
    if(fd < 0) { 
      logline("ERROR","Cannot create socket for SHUTDOWN_AGL command",&c); 
      return false; 
    }
    
    timeval to = {c.socket_timeout,0};
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&to,sizeof(to));
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&to,sizeof(to));
    sockaddr_in a; 
    memset(&a,0,sizeof(a)); 
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)c.agl_cmd_port);
    if(inet_aton(c.agl_ip.c_str(),&a.sin_addr) == 0 || connect(fd,(sockaddr*)&a,sizeof(a))<0) {
        logline("ERROR","Could not connect to AGL Agent for SHUTDOWN_AGL",&c); close(fd); 
        return false;
    }
    
    unsigned long seq;
    { std::lock_guard<std::mutex> l(state_mutex); seq=++shutdown_request_seq; }
    std::string request_id = "agl-shutdown-"+std::to_string((long long)time(NULL))+"-"+std::to_string(seq);
    std::string req="{\"type\":\"SHUTDOWN_AGL\",\"token\":\""+c.agl_token+"\",\"request_id\":\""+request_id+"\",\"mode\":\"EXECUTE\"}\n";
    std::string response; 
    bool ok = send_text(fd,req)&&recv_line(fd,response); 
    close(fd);
    if(!ok) { 
      logline("ERROR","No response from AGL Agent to SHUTDOWN_AGL request (request_id="+request_id+")",&c); 
      return false; 
    }
    std::string status = field(response,"status");
    if(status == "ACCEPTED") { 
      logline("INFO","AGL Agent accepted graceful shutdown request (request_id="+request_id+")",&c); 
      logline("INFO","AGL Agent response: "+response,&c); 
      return true; 
    }
    logline("ERROR","AGL Agent rejected/failed SHUTDOWN_AGL; response: "+response,&c); 
    return false;
}

void record_cockpit_status(const Config& c, 
                           const std::string& st,
                           const char* source) {
    
    if(st != "ONLINE" && st != "OFFLINE") { return; }
    
    bool schedule_recovery = false;
    {
        std::lock_guard<std::mutex> l(state_mutex);
        cockpit_known = true; 
        cockpit_online = (st=="ONLINE"); 
        last_cockpit = time(NULL);
        if(st == "ONLINE") { 
            cockpit_restart_attempted = false; 
            cockpit_recovery_due = 0; 
        }
        else if(!cockpit_restart_attempted && cockpit_recovery_due == 0) {
            cockpit_restart_attempted = true;
            cockpit_recovery_due = time(NULL)+c.cockpit_recovery_grace_sec;
            schedule_recovery = true;
        }
    }
    bool status_transition = false;
    {
        std::lock_guard<std::mutex> l(state_mutex);
        if(!cockpit_status_log_known || cockpit_status_log_online != (st=="ONLINE")) {
            cockpit_status_log_known = true; 
            cockpit_status_log_online = (st=="ONLINE");
            status_transition = true;
        }
    }
    if(status_transition){
        logline(st == "ONLINE"?"INFO":"WARN","Digital Cockpit transitioned to "+st+" via "+source,&c);
    }
    if(schedule_recovery){
        logline("WARN","Digital Cockpit OFFLINE; application recovery deferred for "+
                std::to_string(c.cockpit_recovery_grace_sec)+" seconds",&c);
    }
}

