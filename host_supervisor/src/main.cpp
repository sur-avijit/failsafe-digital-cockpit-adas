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

int main(int argc,char** argv) {

    std::string config_path = "/var/guests/supervisor.json";
    bool do_test_shutdown = false; 
    bool do_shutdown_agl = false; 
    bool do_restart_agl = false;
    
    for(int i=1;i<argc;++i) {
    
        std::string a = argv[i];
        if(a == "--config" && i+1 < argc) config_path = argv[++i];
        else if(a == "--test-shutdown") do_test_shutdown = true;
        else if(a == "--shutdown-agl") do_shutdown_agl = true;
        else if(a == "--restart-agl") do_restart_agl = true;
        else if(a == "--help") {
            std::cout<<"Usage: host_supervisor [--config FILE] [--test-shutdown | --shutdown-agl | --restart-agl]\n"
                     <<"Default: continuous monitoring with autonomous AGL recovery enabled.\n";
            return 0;
        } 
        else { 
          std::cerr<<"Unknown argument: "<<a<<"\n"; 
          return 2; 
        }
    }
    if((do_test_shutdown?1:0)+(do_shutdown_agl?1:0)+(do_restart_agl?1:0)>1) {
        std::cerr<<"Choose only one one-shot action.\n"; 
        return 2;
    }
    Config c; 
    if(!load_config(config_path,c)) { return 2; }
    if(do_test_shutdown) { return test_shutdown(c)?0:3; }
    if(do_shutdown_agl) { return shutdown_agl_command(c)?0:4; }
    if(do_restart_agl) { return restart_agl_command(c)?0:5; }

    signal(SIGINT,on_signal); 
    signal(SIGTERM,on_signal);
    logline("INFO","QNX Host Supervisor v1.2 starting: TCP/shared-memory monitoring + autonomous AGL recovery",&c);
    logline("INFO","QNX guest transport selected: "+c.qnx_transport,&c);
    
    if(c.qnx_transport == "shared_memory"){
        logline("INFO","QNX shared-memory region: "+c.qnx_shm_name+
                " (requested pages="+std::to_string(c.qnx_shm_pages)+")",&c);
    }
    
    logline("INFO","Dashboard status stale threshold: "+std::to_string(c.cockpit_status_stale_sec)+" seconds",&c);
    logline("INFO","Combined Agent/Dashboard failure grace period: "+std::to_string(c.combined_failure_grace_sec)+" seconds",&c);
    logline("INFO","AGL restart cooldown: "+std::to_string(c.restart_cooldown_sec)+" seconds",&c);
    logline("INFO","Dashboard-only application recovery grace period: "+std::to_string(c.cockpit_recovery_grace_sec)+" seconds",&c);
    logline("INFO","AGL QVM config: "+c.agl_qvm_config,&c);
    logline("INFO","QNX ADAS QVM config: "+c.qnx_qvm_config,&c);

    std::thread hb(heartbeat_server,std::ref(c));
    std::thread qnx(run_qnx_guest_transport,std::ref(c));
    std::thread qvm(qvm_monitor,std::ref(c));

    bool heartbeat_state_known = false; 
    bool heartbeat_stale_previous = true;
    bool dashboard_state_known = false;
    bool dashboard_unhealthy_previous = true;
    double combined_failure_since = -1.0;
    double dashboard_failure_since = -1.0;
    bool automatic_recovery_latched = false;
    bool dashboard_app_restart_attempted = false;
    
    //AGL shutdown-transition tracking.
    //An initially STOPPED guest must never trigger automatic startup.
    bool agl_qvm_state_known = false;
    bool agl_qvm_was_running = false;
    double agl_shutdown_detected_at = -1.0;
    bool agl_shutdown_recovery_attempted = false;


    while(running) {
    
        sleep(1);
        time_t now = time(NULL);
        double mono = monotonic_seconds();
        
        /* Observe AGL QVM state in the main supervisor loop.
         * Only a positively observed RUNNING -> STOPPED transition
         * an initiate stopped-guest recovery
         */
        VmProcessState agl_vm_state = find_qvm_process(c.agl_qvm_config);

        if (agl_vm_state.query_ok) {

            if (!agl_qvm_state_known) {
                agl_qvm_state_known = true;
                agl_qvm_was_running = agl_vm_state.found;

                if (!agl_vm_state.found) {
                    logline("WARN",
                            "AGL QVM is initially STOPPED; no automatic startup will be attempted",
                            &c);
                }
            }
            else if (agl_qvm_was_running && !agl_vm_state.found) {

                agl_shutdown_detected_at = mono;
                agl_shutdown_recovery_attempted = false;
                logline("WARN",
                        "AGL RUNNING-to-STOPPED transition detected; starting shutdown cooldown",
                        &c);
            }
            else if (!agl_qvm_was_running && agl_vm_state.found) {

                logline("INFO",
                        "AGL QVM became RUNNING; cancelling pending stopped-guest recovery",
                        &c);
                agl_shutdown_detected_at = -1.0;
                agl_shutdown_recovery_attempted = false;
            }

            agl_qvm_was_running = agl_vm_state.found;
        }

        //Start AGL only after a previously observed shutdown and expiry
        //of the configured cooldown period.
        if (agl_shutdown_detected_at >= 0.0 &&
            !agl_shutdown_recovery_attempted &&
            mono >= 0.0 &&
            mono - agl_shutdown_detected_at >= c.restart_cooldown_sec) {
            agl_shutdown_recovery_attempted = true;
            logline("WARN",
                    "AGL shutdown cooldown expired; evaluating stopped-guest recovery",
                    &c);

            bool recovered = automatic_start_stopped_agl(c);

            if (recovered) {
                logline("INFO",
                        "AGL stopped-guest recovery completed successfully",
                        &c);

                agl_shutdown_detected_at = -1.0;
                combined_failure_since = -1.0;
                dashboard_failure_since = -1.0;
                automatic_recovery_latched = false;
                dashboard_app_restart_attempted = false;
            }
            else {
                logline("ERROR",
                        "AGL stopped-guest recovery attempt failed; no automatic retry for this shutdown event",
                        &c);
            }
        }

        
        bool agent_healthy = false; 
        bool dashboard_healthy = false;
        bool seen = false; 
        bool hb_stale = true;
        {
            std::lock_guard<std::mutex> l(state_mutex);
            seen = hb_seen;
            hb_stale=!hb_seen || last_hb==0 || (now-last_hb)>c.stale_sec;
            agent_healthy=hb_seen && agl_online && last_hb!=0 && !hb_stale;
            bool status_fresh = cockpit_known && last_cockpit!=0 &&
                              (now-last_cockpit) <= c.cockpit_status_stale_sec;
            dashboard_healthy = status_fresh && cockpit_online;
        }

        if(!seen) {
            if(!heartbeat_state_known) logline("INFO","Waiting for first AGL Agent heartbeat",&c);
            heartbeat_state_known = true; 
            heartbeat_stale_previous = true;
        } 
        else if(hb_stale || !agent_healthy) {
            if(!heartbeat_state_known || !heartbeat_stale_previous)
                logline("WARN","AGL Agent heartbeat transitioned to UNHEALTHY/STALE",&c);
            heartbeat_state_known = true; 
            heartbeat_stale_previous = true;
        } 
        else {
            if(heartbeat_state_known && heartbeat_stale_previous)
                logline("INFO","AGL Agent heartbeat recovered",&c);
            heartbeat_state_known = true; 
            heartbeat_stale_previous = false;
        }

        if(!dashboard_state_known || dashboard_unhealthy_previous != !dashboard_healthy) {
        //if(!dashboard_state_known || dashboard_unhealthy_previous==dashboard_healthy) {
            logline(dashboard_healthy?"INFO":"WARN",
                    dashboard_healthy?"Digital Cockpit status is HEALTHY":"Digital Cockpit status is OFFLINE or stale/not yet received",&c);
            dashboard_state_known = true;
            dashboard_unhealthy_previous = !dashboard_healthy;
        }

        //Application-level recovery is reserved for Dashboard-only failure
        //while the AGL Agent remains healthy and responsive.
        if(agent_healthy && !dashboard_healthy) {
        
        
            if(dashboard_failure_since < 0.0) { 
                dashboard_failure_since = mono; 
            }
            
            if(!dashboard_app_restart_attempted && mono-dashboard_failure_since >= c.cockpit_recovery_grace_sec) {
                VmProcessState vm = find_qvm_process(c.agl_qvm_config);
                if(vm.query_ok && vm.found) {
                    logline("WARN","Dashboard remains unhealthy while Agent is healthy; requesting one RESTART_COCKPIT",&c);
                    dashboard_app_restart_attempted = true;
                    send_restart_cockpit(c);
                } 
                else {
                    logline("WARN","Skipping Dashboard application restart: AGL QVM is not confirmed RUNNING",&c);
                    dashboard_app_restart_attempted = true;
                }
            }
        } 
        else {
            dashboard_failure_since = -1.0;
            if(dashboard_healthy) { 
                dashboard_app_restart_attempted = false;
            }
        }

        /* Guest-level recovery requires BOTH independent health channels to
         * be unhealthy continuously for the configured grace period.
         */         
        //if(!agent_healthy && !dashboard_healthy) {
        if(agl_vm_state.query_ok && agl_vm_state.found && !agent_healthy && !dashboard_healthy) {
   
            if(combined_failure_since < 0.0) {
                combined_failure_since = mono;
                logline("WARN","Combined AGL Agent and Dashboard failure detected; starting guest recovery grace timer",&c);
            }
            if(!automatic_recovery_latched && mono-combined_failure_since >= c.combined_failure_grace_sec) {
                automatic_recovery_latched = true; // one attempt per failure episode; no reboot loop
                logline("ERROR","Combined failure persisted for configured grace period; evaluating safe AGL guest recovery",&c);
                bool recovered = automatic_restart_agl(c);
                if(recovered) {
                    logline("INFO","Automatic AGL restart completed; monitoring continues",&c);
                    combined_failure_since = -1.0;
                    dashboard_failure_since = -1.0;
                    dashboard_app_restart_attempted = false;
                } 
                else {
                    logline("ERROR","Automatic AGL recovery was not completed. No forced QVM termination will be attempted; operator attention may be required",&c);
                }
            }
        } 
        else {
            combined_failure_since = -1.0;
            if(agent_healthy && dashboard_healthy){ 
                automatic_recovery_latched = false;
            }
        }
    }

    logline("INFO","Stopping Host Supervisor; guest and QVM processes are untouched",&c);
    stop_qnx_shared_memory_transport();
    hb.join(); 
    qnx.join(); 
    qvm.join();
    
    return 0;
}
