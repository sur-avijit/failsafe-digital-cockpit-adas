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
extern "C" {
#include <hyp_shm.h>
#include <sys/iomgr.h>
}

bool parse_shm_status_record(const char* slot, 
                             const std::string& token,
                             std::string& status) {
    if(!slot) { return false; }
    const size_t n = strnlen(slot,QNX_SHM_SLOT_BYTES);
    if(n == 0 || n >= QNX_SHM_SLOT_BYTES) { return false; }
    
    const std::string msg(slot,n);
    const std::string prefix=std::string(GUEST_SHM_STATUS_PREFIX)+
        GUEST_SHM_STATUS_SEPARATOR+token+GUEST_SHM_STATUS_SEPARATOR;
    if(msg.compare(0,prefix.size(),prefix) != 0) { 
        return false; 
    }
    const std::string value = msg.substr(prefix.size());
    if(value != "ONLINE" && value != "OFFLINE") { 
        return false;
    }
    
    status = value;
    return true;
}

void qnx_shared_memory_server(const Config& c) {
    int chid = ChannelCreate_r(0);
    if(chid < 0) {
        logline("ERROR","Shared-memory ChannelCreate failed: "+std::string(strerror(-chid)),&c);
        running.store(false); 
        return;
    }
    int coid = ConnectAttach_r(0,0,chid,_NTO_SIDE_CHANNEL,0);
    if(coid < 0) {
        logline("ERROR","Shared-memory ConnectAttach failed: "+std::string(strerror(-coid)),&c);
        ChannelDestroy(chid); 
        running.store(false); 
        return;
    }
    qnx_shm_stop_coid.store(coid);
    struct hyp_shm* hsp = hyp_shm_create(0);
    if(!hsp) {
        logline("ERROR","hyp_shm_create failed: "+std::string(strerror(errno)),&c);
        qnx_shm_stop_coid.store(-1);
        ConnectDetach(coid); 
        ChannelDestroy(chid); 
        running.store(false); 
        return;
    }
    // IMPORTANT: shmem_host.c passes the channel ID (chid) here, not coid.
    // Keep this argument identical to the proven standalone host test.
    const int attach_rc = hyp_shm_attach_ext(
        hsp,
        c.qnx_shm_name.c_str(),
        c.qnx_shm_pages,
        chid,                       // shmem_host.c: pass channel ID, not coid
        -1,                         // SIGEV_PULSE_PRIO_INHERIT
        PULSE_CODE_QNX_SHM_NOTIFY,  // code 0, as in shmem_host.c
        NULL,
        0666,
        getgid());
    if(attach_rc != EOK) {
        logline("ERROR","hyp_shm_attach_ext('"+c.qnx_shm_name+"') failed: "+
                std::string(strerror(attach_rc)),&c);
        hyp_shm_detach(hsp); 
        qnx_shm_stop_coid.store(-1);
        ConnectDetach(coid); 
        ChannelDestroy(chid); 
        running.store(false); 
        return;
    }
    const unsigned my_idx = hyp_shm_idx(hsp);
    const unsigned pages = hyp_shm_size(hsp);
    char* data = static_cast<char*>(hyp_shm_data(hsp));
    
    if(!data || pages == 0 || my_idx >= GUEST_SHM_MAX_CLIENTS ||
       static_cast<size_t>(my_idx+1U)*QNX_SHM_SLOT_BYTES >
           static_cast<size_t>(pages)*0x1000U) {
        logline("ERROR","Shared-memory mapping/slot validation failed; transport disabled",&c);
        hyp_shm_detach(hsp); 
        qnx_shm_stop_coid.store(-1);
        ConnectDetach(coid); 
        ChannelDestroy(chid); 
        running.store(false); 
        return;
    }
    unsigned active_mask=hyp_shm_status(hsp)>>GUEST_SHM_MAX_CLIENTS;
    logline("INFO","QNX shared-memory listener attached: name="+
            std::string(hyp_shm_name(hsp))+", index="+std::to_string(my_idx)+
            ", pages="+std::to_string(pages)+", active_mask="+
            std::to_string(active_mask),&c);

    while(running.load()) {
    
        struct _pulse pulse;
        const int rc = MsgReceivePulse(chid,&pulse,sizeof(pulse),NULL);
        if(rc == -1) {
            if(errno == EINTR) { continue; }
            if(!running.load()) { break; }
            logline("ERROR","Shared-memory MsgReceivePulse failed: "+
                    std::string(strerror(errno)),&c);
            break;
        }
        if(pulse.code == PULSE_CODE_QNX_SHM_STOP) {
            //logline("INFO","Shared-memory receiver stop pulse received",&c);
            break;
        }
        if(pulse.code != PULSE_CODE_QNX_SHM_NOTIFY) {
            logline("WARN","Ignoring unexpected shared-memory channel pulse: code="+
                    std::to_string(static_cast<int>(pulse.code)),&c);
            continue;
        }

        // Read the shared status word only after receiving the notification pulse.
        const unsigned status = hyp_shm_status(hsp);
        __sync_synchronize();
        const unsigned pending = status & ((1U<<GUEST_SHM_MAX_CLIENTS)-1U);
        const unsigned new_active = status>>GUEST_SHM_MAX_CLIENTS;
        /*{
            std::ostringstream detail;
            detail << "Shared-memory notification pulse received: code="
                   << static_cast<int>(pulse.code)
                   << ", status=0x" << std::hex << status
                   << ", pending=0x" << pending
                   << ", active_mask=0x" << new_active;
            logline("INFO",detail.str(),&c);
        }*/
        
        if(new_active != active_mask) {
            logline("INFO","Shared-memory client mask changed "+
                    std::to_string(active_mask)+" -> "+std::to_string(new_active),&c);
            active_mask = new_active;
        }
        
        for(unsigned i=0;i<GUEST_SHM_MAX_CLIENTS;++i) {
            if((pending&(1U<<i)) == 0 || i == my_idx) { continue; }

            const char* slot = &data[i*QNX_SHM_SLOT_BYTES];
            std::string reported;
            if(parse_shm_status_record(slot,c.qnx_token,reported)) {
                //logline("INFO","Shared-memory status received from client index "+
                //        std::to_string(i)+": "+reported,&c);
                record_cockpit_status(c,reported,"shared memory");
            } 
            else {
                const size_t n = strnlen(slot,QNX_SHM_SLOT_BYTES);
                const std::string raw(slot,n);
                logline("WARN","Shared-memory notification from client index "+
                        std::to_string(i)+" had an invalid status record (length="+
                        std::to_string(n)+", record='"+raw+"')",&c);
            }
        }
    }
    
    logline("INFO","Detaching QNX shared-memory listener",&c);
    qnx_shm_stop_coid.store(-1);
    hyp_shm_detach(hsp); 
    ConnectDetach(coid); 
    ChannelDestroy(chid);
}

