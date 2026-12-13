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

class QnxGuestTransport {
  public:
      virtual ~QnxGuestTransport() {}
      virtual void run(const Config& config) = 0;
};

class TcpQnxGuestTransport : public QnxGuestTransport {
  public:
      virtual void run(const Config& config) { qnx_report_server(config); }
};

class SharedMemoryQnxGuestTransport : public QnxGuestTransport {
  public:
      virtual void run(const Config& config) { qnx_shared_memory_server(config); }
};

void run_qnx_guest_transport(const Config& config) {

    if(config.qnx_transport == "tcp") {
        TcpQnxGuestTransport transport; transport.run(config); 
        return;
    }
    if(config.qnx_transport == "shared_memory") {
        SharedMemoryQnxGuestTransport transport; transport.run(config); 
        return;
    }
    
    logline("ERROR","Unsupported QNX guest transport selection",&config);
    running.store(false);
}

void stop_qnx_shared_memory_transport() {

    const int coid = qnx_shm_stop_coid.load();
    if(coid>=0) { 
       (void)MsgSendPulse(coid,-1,PULSE_CODE_QNX_SHM_STOP,0);
    }
}

