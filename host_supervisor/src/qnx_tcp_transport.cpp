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

void qnx_report_server(const Config& c) {

    Config bind_config = c;
    bind_config.host_ip = c.qnx_tcp_bind_ip;
    int srv = listener(bind_config,c.qnx_port);
    if(srv < 0) { 
       logline("ERROR","Cannot bind QNX report TCP endpoint "+c.qnx_tcp_bind_ip+":"+std::to_string(c.qnx_port),&c); 
       running = false; 
       return; 
    }
    logline("INFO","QNX report listener (TCP): "+c.qnx_tcp_bind_ip+":"+std::to_string(c.qnx_port),&c);
    
    while(running) {
        
        fd_set set; 
        FD_ZERO(&set); 
        FD_SET(srv,&set); 
        timeval tv = {1,0};
        
        if(select(srv+1, &set, NULL, NULL, &tv) <= 0) { 
          continue; 
        }
        
        int fd = accept(srv,NULL,NULL); 
        if(fd<0) continue;
        
        if(!set_close_on_exec(fd)) {
            logline("ERROR","Could not set close-on-exec on accepted QNX report socket: "+std::string(strerror(errno)),&c);
            close(fd);
            continue;
        }
        timeval to = {c.socket_timeout,0}; 
        setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&to,sizeof(to));
        
        std::string m; 
        
        if(recv_line(fd,m)) {
        
            std::string type = field(m,"type"), token = field(m,"token");
            
            if(!auth_equal(token,c.qnx_token)) {
                logline("WARN","Rejected unauthenticated QNX report",&c);
                send_text(fd,"{\"type\":\"ERROR\",\"status\":\"REJECTED\"}\n");
            } 
            else if(type == "COCKPIT_STATUS") {
                std::string st = field(m,"status");
                if(st == "ONLINE" || st == "OFFLINE") {
                    record_cockpit_status(c,st,"TCP");
                    send_text(fd,"{\"type\":\"ACK\",\"status\":\"OK\"}\n");
                } 
                else 
                    send_text(fd,"{\"type\":\"ERROR\",\"status\":\"BAD_STATUS\"}\n");
            } 
            else if(type == "RECOVERY_REQUEST") {
                std::string reason = field(m,"reason"); 
                if(reason.empty()) { reason = "unspecified"; }
                { 
                   std::lock_guard<std::mutex> l(state_mutex); 
                   recovery_requested = true; 
                   recovery_reason = reason; 
                }
                
                logline("WARN","QNX recovery request recorded: "+reason+" (no action in TEST MODE)",&c);
                send_text(fd,"{\"type\":\"ACK\",\"status\":\"RECORDED\",\"action\":\"NONE_TEST_MODE\"}\n");
            } 
            else 
                send_text(fd,"{\"type\":\"ERROR\",\"status\":\"UNKNOWN_TYPE\"}\n");
        }
        close(fd);
    }
    close(srv);
}

