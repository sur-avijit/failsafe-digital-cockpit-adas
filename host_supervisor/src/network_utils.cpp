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

void on_signal(int) { 
  running.store(false); 
}

// Supervisor descriptors must never survive exec() into a guest QVM process.
// In particular, the heartbeat listener and restart lock are live while the
// AGL QVM is launched from the one-shot --restart-agl path.
bool set_close_on_exec(int fd) {
    int flags = fcntl(fd, F_GETFD);
    if (flags < 0) return false;
    return fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == 0;
}

int socket_cloexec() {

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { return -1; }
    if (!set_close_on_exec(fd)) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }
    return fd;
}

size_t value_pos(const std::string& s,
                 const std::string& key) {
    
    size_t p = s.find("\""+key+"\"");
    if(p == std::string::npos || (p=s.find(':',p)) == std::string::npos) { 
        return p; 
    }
    ++p; 
    while(p<s.size()&&(s[p]==' '||s[p]=='\t')) { 
        ++p; 
    } 
    
    return p;
}

std::string field(const std::string& s,const std::string& key) {

    size_t p = value_pos(s,key); 
    if(p == std::string::npos||p>=s.size()||s[p]!='"') { return ""; }
    size_t e = ++p; 
    bool esc = false;
    for(;e<s.size();++e) { 
      if(!esc&&s[e] == '"') { return s.substr(p,e-p); } 
      if(!esc&&s[e] == '\\') { esc=true; }
      else { esc = false; } 
    }
    return "";
}

bool auth_equal(const std::string& a,const std::string& b) {

    size_t n = a.size()>b.size()?a.size():b.size(); 
    unsigned int d = (unsigned int)(a.size()^b.size());
    for(size_t i=0;i<n;++i) { 
        d|=(unsigned int)((i<a.size()?a[i]:0)^(i<b.size()?b[i]:0)); 
    }
    return d==0;
}

bool recv_line(int fd,
               std::string& s) {
    s.clear(); 
    char c;
    while(s.size() < 4096) { 
      ssize_t n = recv(fd,&c,1,0); 
      if(n <= 0) { return false; }
      if(c == '\n') { return true; } 
      if(c != '\r') { s += c; } 
    }
    return false;
}

bool send_text(int fd,
               const std::string& s) {
    size_t off = 0; 
    while(off < s.size()) { 
      ssize_t n = send(fd,s.data()+off,s.size()-off,0); 
      if(n <= 0) return false; 
      off += (size_t)n; 
    } 
    return true;
}

int listener(const Config& c,
             int port) {

    int fd = socket_cloexec(); 
    if(fd < 0) return -1;
    int yes = 1; 
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes));
    sockaddr_in a; 
    memset(&a,0,sizeof(a)); 
    a.sin_family = AF_INET; 
    a.sin_port = htons((unsigned short)port);
    if(inet_aton(c.host_ip.c_str(),&a.sin_addr)==0 || bind(fd,(sockaddr*)&a,sizeof(a))<0 || listen(fd,c.backlog)<0) { 
      close(fd); 
      return -1; 
    }
    return fd;
}

