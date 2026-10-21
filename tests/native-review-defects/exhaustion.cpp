#include "../historical-native/hardware/native_endpoint.h"
#include <assert.h>
#include <memory>
#include <stdio.h>
static uint64_t now(void *p){return *static_cast<uint64_t *>(p);}
int main(int argc,char **argv){
 assert(argc==2);int in[2],out[2];assert(pipe2(in,O_NONBLOCK)==0);assert(pipe2(out,O_NONBLOCK)==0);
 int root=open(argv[1],O_RDONLY|O_DIRECTORY);assert(root>=0);
 auto endpoint=std::unique_ptr<NativeInput::Endpoint>(new NativeInput::Endpoint(in[0],out[1],root,4096,"exhaustion"));
 NativeInput::EndpointContext c;c.running=true;c.supported=true;c.profile=1;
 unsigned releases=0;c.dispatch.edges.context=&releases;
 c.dispatch.edges.key=[](KBD_KEYS,bool,void *){};
 c.dispatch.edges.button=[](unsigned,bool down,void *p){if(!down)++*static_cast<unsigned *>(p);};
 auto command=[&](const char *line){assert(write(in[1],line,strlen(line))==ssize_t(strlen(line)));endpoint->pump(c);char buf[4096];assert(read(out[0],buf,sizeof(buf))>0);};
 command("{\"v\":1,\"id\":\"held\",\"op\":\"input\",\"args\":{\"deadline_ms\":1000,\"events\":[{\"kind\":\"button\",\"button\":0,\"down\":true,\"after_ms\":0}]}}\n");
 command("{\"v\":1,\"id\":\"shot\",\"op\":\"capture\",\"args\":{\"deadline_ms\":1000}}\n");
 command("{\"v\":1,\"id\":\"suffix\",\"op\":\"input\",\"args\":{\"deadline_ms\":1000,\"events\":[{\"kind\":\"button\",\"button\":0,\"down\":false,\"after_ms\":100}]}}\n");
 unsigned char pixels[4]={},palette[1024]={};CaptureFrame::View view={0,0,2,2,8,4,2,pixels,palette};
 CaptureFrame::Clock clock(UINT64_MAX);
 struct Context {NativeInput::Endpoint *endpoint;NativeInput::EndpointContext context;uint64_t done;} observer{endpoint.get(),c,0};
 auto frame=[](const CaptureFrame::View &v,void *p){auto &o=*static_cast<Context *>(p);o.endpoint->completed_frame(v,o.context,now,&o.done);};
 assert(!clock.end(true,true,false,false,view,frame,&observer));assert(clock.exhausted() && clock.sequence()==UINT64_MAX);
 c.frame_exhausted=clock.exhausted();c.running=false;
 endpoint->pump(c);
 assert(endpoint->closed());auto epoch=endpoint->epoch();assert(epoch==1);
 assert(endpoint->retained_receipt("held")->state==NativeInput::State::Dispatched);
 assert(endpoint->retained_receipt("held")->prefix==1);
 assert(endpoint->retained_receipt("shot")->reason==NativeInput::Error::CounterExhausted);
 assert(endpoint->retained_receipt("suffix")->reason==NativeInput::Error::DependencyInvalidated);
 assert(endpoint->retained_receipt("suffix")->prefix==0);
 assert(endpoint->retained_cleanup().state==NativeInput::CleanupState::Deferred);
 for(unsigned i=0;i<10;i++)endpoint->pump(c);
 assert(endpoint->epoch()==epoch && releases==0 && clock.sequence()==UINT64_MAX);
 c.running=true;endpoint->pump(c);endpoint->pump(c);
 assert(releases==1 && endpoint->epoch()==epoch);
 assert(endpoint->retained_cleanup().state==NativeInput::CleanupState::Dispatched);
 puts("KD-D01 max renderer exhaustion close-once/stopped/resume/terminal PASS (composed)");
 close(in[0]);close(in[1]);close(out[0]);close(out[1]);close(root);
}
