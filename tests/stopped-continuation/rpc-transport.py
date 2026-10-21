#!/usr/bin/env python3
"""Exercise the selected production POSIX transport, no guest emulator doubles."""
import os, pathlib, subprocess, tempfile
root=pathlib.Path(__file__).resolve().parents[2]
w=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'rpc-transport'
w.mkdir(exist_ok=True)
(w/'config.h').write_text('#define C_DEBUG 1\n#define C_DOSBOX_AGENT 1\n')
(w/'check.cpp').write_text(r'''
#include "config.h"
#include "rpc_transport.h"
#include <cassert>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstring>
#include <fstream>
using namespace dosbox_agent;
int main(int argc,char**argv){
 assert(argc==2); AgentConfig config;config.transport=AgentTransport::UnixSocket;
 config.endpoint=std::string(argv[1])+"/socket";config.max_message_bytes=16;
 auto transport=AGENT_CreateLocalTransport(config.transport);std::string error;
 auto handler=[](const std::string&s){return s;};
 {std::ofstream file(config.endpoint);file<<"preserve";}
 assert(!transport->Start(config,handler,&error));
 {std::ifstream file(config.endpoint);std::string value;file>>value;assert(value=="preserve");}
 unlink(config.endpoint.c_str());
 assert(transport->Start(config,handler,&error));
 struct stat st={};assert(!stat(config.endpoint.c_str(),&st) && (st.st_mode&0777)==0600);
 auto connect_client=[&](){int fd=socket(AF_UNIX,SOCK_STREAM,0);assert(fd>=0);
 sockaddr_un address={};address.sun_family=AF_UNIX;
 std::strcpy(address.sun_path,config.endpoint.c_str());
 assert(!connect(fd,(sockaddr*)&address,sizeof(address)));return fd;};
 int fd=connect_client();assert(send(fd,"one\r\ntwo\n",9,0)==9);
 char buffer[128];std::string result;
 while(result.size()<8){auto n=recv(fd,buffer,sizeof(buffer),0);assert(n>0);result.append(buffer,n);}
 assert(result=="one\ntwo\n");close(fd);
 fd=connect_client();assert(send(fd,"12345678901234567",17,0)==17);
 assert(recv(fd,buffer,sizeof(buffer),0)==0);close(fd);
 // Stop must independently interrupt a blocked client and remove only its endpoint.
 fd=connect_client();transport->Stop();close(fd);
 assert(lstat(config.endpoint.c_str(),&st)<0);
 assert(transport->Start(config,handler,&error));
 unlink(config.endpoint.c_str());{std::ofstream replacement(config.endpoint);replacement<<"replacement";}
 transport->Stop();
 {std::ifstream file(config.endpoint);std::string value;file>>value;assert(value=="replacement");}
 unlink(config.endpoint.c_str());
}
''')
subprocess.run(['c++','-std=c++14','-pthread','-I'+str(w),'-I'+str(root/'include'),'-I'+str(root/'src/agent/transport'),str(root/'src/agent/transport/local_transport.cpp'),str(w/'check.cpp'),'-o',str(w/'check')],check=True)
subprocess.run([str(w/'check'),tempfile.mkdtemp(prefix='private-',dir=w)],check=True,timeout=15)
print('PASS production Unix transport framing, reconnect, oversized loss, stop, preexisting/replaced endpoint preservation')
