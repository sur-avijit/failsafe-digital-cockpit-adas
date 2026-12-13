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

bool shutdown_agl_command(const Config& c) {

    signal(SIGINT,on_signal); 
    signal(SIGTERM,on_signal);
    std::thread hb_probe(heartbeat_server,std::ref(c));
    
    // Allow several heartbeat intervals for the AGL Agent to prove it is alive.
    for(int i=0;i<4 && running;++i) {
        bool seen = false; 
        bool healthy = false;
        { 
          std::lock_guard<std::mutex> l(state_mutex); 
          time_t now=time(NULL); 
          seen=hb_seen; 
          healthy=seen&&agl_online&&(now-last_hb)<=c.stale_sec; 
        }
        if(healthy) break;
        sleep(1);
    }
    VmProcessState agl = find_qvm_process(c.agl_qvm_config);
    VmProcessState qnx = find_qvm_process(c.qnx_qvm_config);
    if(!agl.query_ok || !qnx.query_ok) {
        std::cerr<<"Cannot verify QVM process state; refusing shutdown.\n"; 
        running = false; 
        hb_probe.join(); 
        return false;
    }
    if(!agl.found) { 
        std::cerr<<"AGL QVM is not running; shutdown request unnecessary.\n"; 
        running = false; 
        hb_probe.join(); 
        return false; 
    }
    if(!qnx.found) { 
        std::cerr<<"QNX ADAS QVM is not confirmed RUNNING; refusing AGL shutdown.\n"; 
        running = false; 
        hb_probe.join(); 
        return false; 
    }
    bool healthy = false;
    { 
      std::lock_guard<std::mutex> l(state_mutex); 
      time_t now = time(NULL); 
      healthy = hb_seen&&agl_online&&(now-last_hb)<=c.stale_sec; 
    }
    if(!healthy) { 
        std::cerr<<"AGL heartbeat is not healthy; refusing shutdown request.\n"; 
        running = false; 
        hb_probe.join(); 
        return false; 
    }
    
    std::cout<<"Preconditions passed: AGL QVM RUNNING, AGL heartbeat HEALTHY, QNX ADAS QVM RUNNING.\n";
    std::cout<<"Sending authenticated graceful shutdown request to AGL Agent...\n";
    bool result = send_shutdown_agl(c);
    running = false; 
    hb_probe.join();
    return result;
}


bool wait_for_heartbeat(const Config& c, 
                        int timeout_sec) {
                        
    for(int i=0; i<timeout_sec && running; ++i) {
        bool healthy = false;
        { 
          std::lock_guard<std::mutex> l(state_mutex); 
          time_t now = time(NULL);
          healthy = hb_seen && agl_online && last_hb != 0 && (now-last_hb) <= c.stale_sec; 
        }
        if(healthy) { return true; }
        sleep(1);
    }
    return false;
}

bool wait_for_cockpit_online(const Config& c, 
                             int timeout_sec) {
                             
    for(int i=0; i<timeout_sec && running; ++i) {
        bool healthy = false;
        { 
          std::lock_guard<std::mutex> l(state_mutex); 
          time_t now=time(NULL);
          healthy = cockpit_known && cockpit_online && last_cockpit!=0 &&
                  (now-last_cockpit)<=c.cockpit_status_stale_sec; 
        }
        if(healthy) { return true; }
        sleep(1);
    }
    return false;
}


bool wait_for_qvm_state(const std::string& config_path,
                        bool want_running,
                        int timeout_sec,
                        int* observed_pid) {
                                                              
    for(int i=0; i<timeout_sec && running; ++i) {
        VmProcessState st = find_qvm_process(config_path);
        if(!st.query_ok) {
            return false;
        }
        
        if(st.found == want_running) {
            if(observed_pid) *observed_pid=st.pid;
            return true;
        }
        sleep(1);
    }
    return false;
}


bool launch_agl_qvm(const Config& c) {

    //Refuse to launch if an instance is already visible.
    VmProcessState before = find_qvm_process(c.agl_qvm_config);

    if (!before.query_ok) {
        logline("ERROR",
                "Cannot query QVM processes before AGL launch", &c);
        return false;
    }

    if (before.found) {
        logline("ERROR",
                "Refusing to launch AGL: an AGL QVM instance is already running (PID " +
                std::to_string(before.pid) + ")", &c);
        return false;
    }

    int exec_pipe[2];

    if (pipe(exec_pipe) < 0) {
        logline("ERROR",
                "Cannot create exec-status pipe for qvm launch", &c);
        return false;
    }

    (void)fcntl(exec_pipe[1], F_SETFD, FD_CLOEXEC);

    pid_t child = fork();

    if (child < 0) {
        close(exec_pipe[0]);
        close(exec_pipe[1]);
        logline("ERROR",
                "fork() failed while launching AGL QVM", &c);
        return false;
    }

    if (child == 0) {
        close(exec_pipe[0]);
        //Detach the AGL QVM launcher from the supervisor's terminal.
        if (setsid() < 0) {
            int e = errno;
            (void)write(exec_pipe[1], &e, sizeof(e));
            _exit(127);
        }

        //Redirect standard input/output/error to /dev/null.
        int null_fd = open("/dev/null", O_RDWR);

        if (null_fd < 0) {
            int e = errno;
            (void)write(exec_pipe[1], &e, sizeof(e));
            _exit(127);
        }

        if (dup2(null_fd, STDIN_FILENO) < 0 ||
            dup2(null_fd, STDOUT_FILENO) < 0 ||
            dup2(null_fd, STDERR_FILENO) < 0) {

            int e = errno;
            (void)write(exec_pipe[1], &e, sizeof(e));
            _exit(127);
        }

        if (null_fd > STDERR_FILENO) {
            close(null_fd);
        }

        //Execute the AGL QVM.
        std::string arg = "@" + c.agl_qvm_config;

        execlp("qvm", "qvm", arg.c_str(), (char*)NULL);

        //Reached only if execlp() fails.
        int e = errno;
        (void)write(exec_pipe[1], &e, sizeof(e));
        _exit(127);
    }

    close(exec_pipe[1]);

    int child_errno = 0;
    ssize_t n = read(exec_pipe[0], &child_errno, sizeof(child_errno));

    close(exec_pipe[0]);

    if (n > 0) {
        int status = 0;
        (void)waitpid(child, &status, 0);

        logline("ERROR",
                "Could not start AGL QVM: " +
                std::string(strerror(child_errno)), &c);
        return false;
    }

    logline("INFO",
            "Started AGL QVM in detached background session (PID " +
            std::to_string((long)child) + ") using " +
            c.agl_qvm_config, &c);

    return true;
}



/* 
* A monotonic timestamp is used because the target RTC may be unset (e.g. 1970)
*/
double monotonic_seconds() {
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts) != 0) { return -1.0; }
    return (double)ts.tv_sec + (double)ts.tv_nsec/1000000000.0;
}

int acquire_restart_lock(const Config& c) {

    int fd = open(c.restart_lock_file.c_str(),O_CREAT|O_RDWR,0600);
    if(fd < 0) { logline("ERROR","Cannot open restart lock file: "+c.restart_lock_file+": "+strerror(errno),&c); return -1; }
    if(!set_close_on_exec(fd)) {
        int saved_errno=errno;
        close(fd);
        logline("ERROR","Cannot set close-on-exec on restart lock descriptor: "+std::string(strerror(saved_errno)),&c);
        return -1;
    }
    struct flock fl; memset(&fl,0,sizeof(fl)); fl.l_type=F_WRLCK; fl.l_whence=SEEK_SET;
    if(fcntl(fd,F_SETLK,&fl)<0) {
        logline("ERROR","Another AGL restart operation holds the lock; refusing duplicate request",&c);
        close(fd); return -1;
    }
    return fd; // held until close()
}


bool check_and_record_cooldown(const Config& c) {

    if(c.restart_cooldown_sec == 0) { return true; }
    double now = monotonic_seconds();
    if(now < 0) { 
      logline("ERROR","CLOCK_MONOTONIC unavailable; refusing restart to preserve cooldown protection",&c); 
      return false; 
    }
    
    double previous = -1.0;
    { std::ifstream in(c.restart_state_file.c_str()); if(in) in>>previous; }
    // If monotonic time moved backwards, a reboot occurred; the old cooldown
    // cannot be compared safely and is treated as expired.
    if(previous>=0.0 && now>=previous) {
        double elapsed=now-previous;
        if(elapsed<(double)c.restart_cooldown_sec) {
            int remaining=(int)((double)c.restart_cooldown_sec-elapsed+0.999);
            logline("ERROR","AGL restart cooldown active; retry refused for another "+std::to_string(remaining)+" seconds",&c);
            return false;
        }
    }
    std::string tmp=c.restart_state_file+".tmp";
    int fd=open(tmp.c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600);
    if(fd<0) { logline("ERROR","Cannot write restart cooldown state: "+tmp,&c); return false; }
    char buf[64]; 
    int n = snprintf(buf,sizeof(buf),"%.6f\n",now);
    bool ok = write(fd,buf,(size_t)n)==n && fsync(fd)==0;
    close(fd);
    if(!ok || rename(tmp.c_str(),c.restart_state_file.c_str())<0) {
        unlink(tmp.c_str()); 
        logline("ERROR","Could not persist restart cooldown state; refusing restart",&c); 
        return false;
    }
    return true;
}

bool verify_adas_running(const Config& c,const std::string& phase) {
    VmProcessState qnx = find_qvm_process(c.qnx_qvm_config);
    if(!qnx.query_ok || !qnx.found) {
        logline("ERROR","QNX ADAS QVM is not confirmed RUNNING "+phase+"; aborting AGL lifecycle operation",&c);
        return false;
    }
    return true;
}


bool restart_agl_command(const Config& c) {

    signal(SIGINT,on_signal); 
    signal(SIGTERM,on_signal);
    int restart_lock_fd = acquire_restart_lock(c);
    if(restart_lock_fd < 0) { return false; }
    
    logline("INFO","v1.2 restart lock acquired; checking safety preconditions",&c);
    // One-shot operation: never attempt a restart if either guest's state is uncertain.
    VmProcessState agl = find_qvm_process(c.agl_qvm_config);
    VmProcessState qnx = find_qvm_process(c.qnx_qvm_config);
    
    if(!agl.query_ok || !qnx.query_ok) { 
        logline("ERROR","Cannot verify both QVM process states; refusing AGL restart",&c); 
        close(restart_lock_fd); 
        return false; 
    }
    if(!agl.found) { 
        logline("ERROR","AGL QVM is not running; refusing restart (use the normal AGL start procedure)",&c); 
        close(restart_lock_fd); 
        return false; 
    }
    if(!qnx.found) { 
        logline("ERROR","QNX ADAS QVM is not confirmed RUNNING; refusing AGL restart",&c); 
        close(restart_lock_fd); 
        return false; 
    }

    // Start a temporary heartbeat listener and require a fresh healthy heartbeat.
    { 
      std::lock_guard<std::mutex> l(state_mutex); 
      hb_seen = false; 
      agl_online = false; 
      last_hb = 0; 
    
    }
    std::thread hb_probe(heartbeat_server,std::ref(c));
    bool healthy = wait_for_heartbeat(c,4);
    if(!healthy) {
        logline("ERROR","AGL heartbeat is not healthy; refusing restart",&c);
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false;
    }
    agl = find_qvm_process(c.agl_qvm_config); qnx=find_qvm_process(c.qnx_qvm_config);
    if(!agl.query_ok || !qnx.query_ok || !agl.found || !qnx.found) {
        logline("ERROR","QVM safety preconditions changed during heartbeat verification; refusing restart",&c);
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false;
    }
    logline("INFO","v1.2 restart preconditions passed: AGL QVM RUNNING, AGL heartbeat HEALTHY, QNX ADAS QVM RUNNING",&c);
    if(!check_and_record_cooldown(c)) { 
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false; 
    }
    logline("INFO","Restart cooldown recorded; requesting authenticated graceful AGL shutdown",&c);
    if(!send_shutdown_agl(c)) { 
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false; 
    }

    logline("INFO","Waiting up to "+std::to_string(c.shutdown_timeout_sec)+" seconds for AGL QVM to stop",&c);
    if(!wait_for_qvm_state(c.agl_qvm_config,false,c.shutdown_timeout_sec)) {
        logline("ERROR","AGL QVM did not stop within the shutdown timeout; refusing to launch another instance",&c);
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false;
    }
    logline("INFO","AGL QVM stop confirmed",&c);

    //Recheck safety island immediately before launching AGL again.
    if(!verify_adas_running(c,"immediately before AGL relaunch")) {
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false;
    }
    if(!launch_agl_qvm(c)) { 
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false; 
    }

    logline("INFO","Waiting up to "+std::to_string(c.startup_timeout_sec)+" seconds for the new AGL QVM process",&c);
    int new_pid = -1;
    if(!wait_for_qvm_state(c.agl_qvm_config,true,c.startup_timeout_sec,&new_pid)) {
        logline("ERROR","New AGL QVM process was not detected before startup timeout",&c);
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false;
    }
    logline("INFO","New AGL QVM process detected (PID "+std::to_string(new_pid)+")",&c);

    //Discard any stale state; require a RUNNING heartbeat received after restart.
    { std::lock_guard<std::mutex> l(state_mutex); hb_seen=false; agl_online=false; last_hb=0; }
    logline("INFO","Waiting up to "+std::to_string(c.startup_timeout_sec)+" seconds for a healthy AGL Agent heartbeat",&c);
    bool recovered=wait_for_heartbeat(c,c.startup_timeout_sec);
    if(!verify_adas_running(c,"after AGL restart")) {
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false;
    }
    if(!recovered) {
        logline("ERROR","AGL QVM started, but healthy AGL Agent heartbeat did not return before timeout",&c);
        running = false; 
        hb_probe.join(); 
        close(restart_lock_fd); 
        return false;
    }
    logline("INFO","AGL Agent heartbeat HEALTHY; AGL restart completed successfully",&c);
    logline("INFO","QNX ADAS QVM remains RUNNING and was not restarted",&c);
    running = false; 
    hb_probe.join();
    close(restart_lock_fd); return true;
}


/* 
* The monitoring listeners remain active throughout this operation. The AGL Agent
* command channel must still accept an authenticated graceful shutdown; if it
* does not, we fail safe and never kill the QVM process.
*/
bool automatic_restart_agl(const Config& c) {

    int restart_lock_fd = acquire_restart_lock(c);
    if(restart_lock_fd < 0) {
        logline("ERROR","Automatic AGL recovery could not acquire restart lock; no action taken",&c);
        return false;
    }
    logline("WARN","Automatic AGL recovery starting after persistent combined Agent/Dashboard failure",&c);

    VmProcessState agl = find_qvm_process(c.agl_qvm_config);
    VmProcessState qnx = find_qvm_process(c.qnx_qvm_config);
    if(!agl.query_ok || !qnx.query_ok || !agl.found || !qnx.found) {
        logline("ERROR","Automatic recovery refused: both AGL and QNX ADAS QVM states must be positively verified RUNNING",&c);
        close(restart_lock_fd); 
        return false;
    }
    if(!check_and_record_cooldown(c)) {
        logline("ERROR","Automatic AGL recovery blocked by restart cooldown or cooldown-state error",&c);
        close(restart_lock_fd); 
        return false;
    }

    logline("INFO","Requesting authenticated graceful AGL shutdown; no forced QVM termination is permitted",&c);
    if(!send_shutdown_agl(c)) {
        logline("ERROR","AGL Agent did not accept graceful shutdown. Automatic recovery aborted; QVM left untouched",&c);
        close(restart_lock_fd); 
        return false;
    }

    logline("INFO","Waiting up to "+std::to_string(c.shutdown_timeout_sec)+" seconds for AGL QVM to stop",&c);
    if(!wait_for_qvm_state(c.agl_qvm_config,false,c.shutdown_timeout_sec)) {
        logline("ERROR","AGL QVM did not stop cleanly; refusing to launch another instance",&c);
        close(restart_lock_fd); 
        return false;
    }
    logline("INFO","AGL QVM stop confirmed",&c);

    if(!verify_adas_running(c,"immediately before autonomous AGL relaunch")) {
        close(restart_lock_fd); 
        return false;
    }

    // Discard health reports from the previous guest instance before relaunch.
    { 
      std::lock_guard<std::mutex> l(state_mutex);
      hb_seen = false; 
      agl_online = false; 
      last_hb = 0;
      cockpit_known = false; 
      cockpit_online = false; 
      last_cockpit = 0;
      cockpit_status_log_known = false; 
    }

    if(!launch_agl_qvm(c)) { 
      close(restart_lock_fd); 
      return false; 
    }
    logline("INFO","Waiting up to "+std::to_string(c.startup_timeout_sec)+" seconds for the relaunched AGL QVM",&c);
    int new_pid = -1;
    if(!wait_for_qvm_state(c.agl_qvm_config,true,c.startup_timeout_sec,&new_pid)) {
        logline("ERROR","Relaunched AGL QVM was not detected before startup timeout",&c);
        close(restart_lock_fd); 
        return false;
    }
    logline("INFO","Relaunched AGL QVM detected (PID "+std::to_string(new_pid)+")",&c);

    logline("INFO","Waiting for a fresh healthy AGL Agent heartbeat",&c);
    bool agent_ok = wait_for_heartbeat(c,c.startup_timeout_sec);
    bool adas_ok = verify_adas_running(c,"after autonomous AGL relaunch");
    if(!agent_ok || !adas_ok) {
        logline("ERROR","Autonomous recovery incomplete: AGL Agent heartbeat or ADAS safety verification failed",&c);
        close(restart_lock_fd); 
        return false;
    }
    logline("INFO","AGL Agent heartbeat restored; waiting for fresh Dashboard ONLINE status",&c);
    bool cockpit_ok = wait_for_cockpit_online(c,c.startup_timeout_sec);
    if(!cockpit_ok) {
        logline("ERROR","AGL Agent recovered but Dashboard ONLINE status did not return before timeout",&c);
        close(restart_lock_fd); 
        return false;
    }
    logline("INFO","AGL Agent and Digital Cockpit are healthy; autonomous recovery completed",&c);
    logline("INFO","QNX ADAS QVM remains RUNNING and was not restarted",&c);
    close(restart_lock_fd);
    return true;
}


/*
* Recovery path for an AGL QVM that was observed RUNNING and then
* transitioned to STOPPED. This function never requests guest shutdown.
*/
bool automatic_start_stopped_agl(const Config& c) {

    int restart_lock_fd = acquire_restart_lock(c);
    if (restart_lock_fd < 0) {
        logline("ERROR",
                "Stopped-guest recovery could not acquire restart lock; no action taken",
                &c);
        return false;
    }

    logline("WARN",
            "Starting recovery for previously running AGL guest detected STOPPED",
            &c);

    VmProcessState agl = find_qvm_process(c.agl_qvm_config);
    VmProcessState qnx = find_qvm_process(c.qnx_qvm_config);

    if (!agl.query_ok || agl.found) {
        logline("ERROR",
                "AGL state is not positively confirmed STOPPED; refusing launch",
                &c);
        close(restart_lock_fd);
        return false;
    }

    if (!qnx.query_ok || !qnx.found) {
        logline("ERROR",
                "QNX ADAS QVM is not positively confirmed RUNNING; refusing AGL launch",
                &c);
        close(restart_lock_fd);
        return false;
    }

    // Retain the existing protection against repeated restart attempts.
    if (!check_and_record_cooldown(c)) {
        logline("ERROR",
                "Stopped-guest recovery blocked by restart cooldown or cooldown-state error",
                &c);
        close(restart_lock_fd);
        return false;
    }

    // Discard health information belonging to the previous AGL instance.
    {
        std::lock_guard<std::mutex> l(state_mutex);
        hb_seen = false;
        agl_online = false;
        last_hb = 0;

        cockpit_known = false;
        cockpit_online = false;
        last_cockpit = 0;
        cockpit_status_log_known = false;
    }

    // Recheck both guests immediately before launching AGL.
    agl = find_qvm_process(c.agl_qvm_config);
    qnx = find_qvm_process(c.qnx_qvm_config);

    if (!agl.query_ok || agl.found || !qnx.query_ok || !qnx.found) {
        logline("ERROR",
                "QVM safety state changed before AGL launch; recovery aborted",
                &c);
        close(restart_lock_fd);
        return false;
    }

    if (!launch_agl_qvm(c)) {
        close(restart_lock_fd);
        return false;
    }

    logline("INFO",
            "Waiting up to " + std::to_string(c.startup_timeout_sec) +
            " seconds for AGL QVM startup",
            &c);

    int new_pid = -1;
    if (!wait_for_qvm_state(c.agl_qvm_config, true,
                            c.startup_timeout_sec, &new_pid)) {
        logline("ERROR",
                "AGL QVM did not become RUNNING before startup timeout",
                &c);
        close(restart_lock_fd);
        return false;
    }

    logline("INFO",
            "AGL QVM started successfully; PID " + std::to_string(new_pid),
            &c);

    bool agent_ok = wait_for_heartbeat(c, c.startup_timeout_sec);
    bool adas_ok = verify_adas_running(c, "after stopped-guest recovery");

    if (!agent_ok || !adas_ok) {
        logline("ERROR",
                "AGL startup incomplete: Agent heartbeat or QNX ADAS verification failed",
                &c);
        close(restart_lock_fd);
        return false;
    }

    bool dashboard_ok = wait_for_cockpit_online(c, c.startup_timeout_sec);
    if (!dashboard_ok) {
        logline("ERROR",
                "AGL Agent recovered but Dashboard ONLINE status did not return",
                &c);
        close(restart_lock_fd);
        return false;
    }

    logline("INFO",
            "Stopped-guest recovery completed: AGL Agent and Dashboard are healthy",
            &c);
    logline("INFO",
            "QNX ADAS QVM remains RUNNING and was not restarted",
            &c);

    close(restart_lock_fd);
    return true;
}


bool test_shutdown(const Config& c) {
    
    int fd = socket_cloexec(); 
    if(fd < 0) { return false; }
    
    timeval to = {c.socket_timeout,0}; 
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&to,sizeof(to)); 
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&to,sizeof(to));
    sockaddr_in a; 
    memset(&a,0,sizeof(a)); 
    a.sin_family = AF_INET; 
    a.sin_port = htons((unsigned short)c.agl_cmd_port);
    if(inet_aton(c.agl_ip.c_str(),&a.sin_addr)==0||connect(fd,(sockaddr*)&a,sizeof(a))<0) { 
      close(fd); 
      return false; 
    }
    
    std::string req = "{\"type\":\"SHUTDOWN_AGL\",\"token\":\""+c.agl_token+"\",\"request_id\":\"host-test-simulate\",\"mode\":\"SIMULATE\"}\n";
    
    std::string response; 
    bool ok = send_text(fd,req)&&recv_line(fd,response); 
    close(fd);
    
    if(ok) std::cout<<"AGL Agent response: "<<response<<"\n"; 
    else std::cerr<<"No valid response from AGL Agent\n";
    
    return ok;
}

