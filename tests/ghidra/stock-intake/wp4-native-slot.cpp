// GPL-2.0-or-later. Pure owner model: no emulator or guest execution.
#include "native_debug_execution.h"
#include <cassert>
#include <iostream>
int main() {
 using namespace NativeDebug;
 Execution e; auto a=e.attach(Frontend::Lua,41);
 assert(a.serial && !e.attach(Frontend::Agent,42).serial);
 auto c=e.context(77); Request r;
 r.frontend=Frontend::Lua;r.attachment=a;r.expected=c;
 assert(e.enqueue(r,c,true)==Admission::Accepted);
 auto op=e.operation();
 assert(e.state()==State::Pending && e.enqueue(r,c,true)==Admission::Busy);
 assert(e.requestBreak(a,op+1)==BreakResult::NoCurrent);
 assert(e.requestBreak(a,op)==BreakResult::Accepted);
 assert(e.state()==State::Pending);
 assert(e.settlePendingBreak(a,op));
 assert(e.result(a)->break_caused_stop && e.result(a)->decoder_calls==0);
 assert(e.enqueue(r,c,true)==Admission::Capacity);
 Result out;
 assert(!e.take(a,op+1,out) && e.state()==State::Terminal);
 assert(e.take(a,op,out) && e.state()==State::Empty);
 assert(!e.take(a,op,out));
 auto next=e.context(77);r.expected=next;
 assert(e.enqueue(r,next,true)==Admission::Accepted);
 Request active;assert(e.activate(77,active));
 assert(e.requestBreak(a,e.operation())==BreakResult::Accepted);
 assert(e.state()==State::Active);
 assert(e.recordInstructionCompleted(e.operation()));
 assert(!e.recordBreakCausedStop(e.operation()));
 assert(e.close(a));e.settle(1,false);
 assert(!e.take(a,e.operation(),out));assert(e.detach(a));
 std::cout<<"PASS pure native slot: exclusive attachment, Pending, unconsumed capacity, exact take, Break acknowledgement, completion precedence, disposal revocation\n";
}
