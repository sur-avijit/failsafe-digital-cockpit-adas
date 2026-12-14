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

void logline(const std::string& level,
             const std::string& msg,
             const Config* c) {
    
    std::lock_guard<std::mutex> l(log_mutex);
    time_t t = time(NULL); 
    char stamp[40]; 
    tm* pt = localtime(&t);
    if(pt) { 
        strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M:%S",pt); 
    }
    else { 
        strcpy(stamp,"time-unknown"); 
    }
    
    std::string line = "["+std::string(stamp)+"] ["+level+"] "+msg;
    std::cout<<line<<std::endl;
    if(c && !c->log_file.empty()) { 
      std::ofstream f(c->log_file.c_str(),std::ios::app); 
      if(f) f<<line<<"\n"; 
    }
}

