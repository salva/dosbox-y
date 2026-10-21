/* GPL-2.0-or-later. Historical native transport adapter for shared tasks.
 * Retained for regression/migration only; Lua must not call this parser.
 */
#ifndef DOSBOX_NATIVE_ENDPOINT_H
#define DOSBOX_NATIVE_ENDPOINT_H
#include "../../../src/hardware/live_tasks.h"
#include "native_transport.h"
#include "../include/native_request.h"
namespace NativeInput {
class Endpoint {
    Transport transport_;
    Tasks tasks_;
    RequestParser parser_;
    char instance_[65]={};
    static bool receive(const char *line,size_t length,void *context) {
        return static_cast<Endpoint *>(context)->request(line,length);
    }
    static void congested(void *context) {
        static_cast<Endpoint *>(context)->tasks_.invalidate(Error::Busy);
    }
    bool request(const char *line,size_t length) {
        Request request;Error error=parser_.parse(line,length,request);
        bool control=request.op==Operation::Poll||request.op==Operation::Cancel||
            request.op==Operation::Ack||request.op==Operation::Release;
        if(control?!transport_.control_available():!transport_.ordinary_available()) {
            tasks_.invalidate(Error::Busy);transport_.defer_frame();return true;
        }
        auto result=tasks_.execute(request,error);
        Response response;
        response.begin(instance_,request.id[0]?request.id:nullptr,request.op,result.error);
        tasks_.format(response,request,result);
        if(!response.end()){tasks_.channel_fault();return false;}
        return transport_.reply(control,response.data(),response.size());
    }
public:
    Endpoint(int input,int output,int root,size_t limit,const char *instance)
        :transport_(input,output),tasks_(root,limit) {
        if(instance && strlen(instance)<=64)strcpy(instance_,instance);
        if(!instance_[0])tasks_.channel_fault();
    }
    uint64_t epoch() const {return tasks_.epoch();}
    bool closed() const {return tasks_.closed()||transport_.closed();}
    const Receipt *retained_receipt(const char *id) const {return tasks_.retained_receipt(id);}
    const Cleanup &retained_cleanup() const {return tasks_.retained_cleanup();}
    void pump(EndpointContext context,TransportIO io=TransportIO()) {
        tasks_.pump(context,false);
        if(!closed())transport_.pump(context.host,receive,congested,this,io);
        if(transport_.closed())tasks_.channel_fault();
        tasks_.pump(context);
    }
    void completed_frame(const CaptureFrame::View &view,EndpointContext context,
                         uint64_t (*now)(void *),void *clock_context,
                         CapturePNG::IO io=CapturePNG::IO(),CapturePNG::FileIO fileio=CapturePNG::FileIO()) {
        tasks_.completed_frame(view,context,now,clock_context,io,fileio);
    }
};
}
#endif
