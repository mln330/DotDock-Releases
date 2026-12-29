#include "wisp/shell/dotdock_runway.hpp"
#include <cassert>
#include <iostream>
using wisp::shell::dotdock::AllowanceRunway;
using E=AllowanceRunway::Estimate;
using wisp::shell::dotdock::QuietSignal;
static constexpr uint64_t h=3600*1000ULL;
static constexpr uint32_t week=604800;
int main(){
 AllowanceRunway r;
 r.observe("Dot quota",90,week,0,0);r.observe("Work/Codex weekly",90,week+1,0,0);r.observe("Work/Codex weekly",90,week,0,901);assert(!r.size());
 r.observe("Work/Codex weekly",80,week,0,0);assert(r.size()==1);
 r.observe("Work/Codex weekly",80,week,30000,30);assert(r.size()==1); // reread same authenticated snapshot
 r.observe("Work/Codex weekly",75,week-7200,2*h,0);assert(r.size()==2);
 r.observe("Work/Codex weekly",60,week-14400,4*h,0);assert(r.size()==3);
 auto p=r.projection(60,4*h);assert(p.state==E::BeforeReset&&p.seconds==12*3600);
 assert(r.projection(60,4*h+901000).state==E::Insufficient);
 assert(r.projection(59,4*h).state==E::Insufficient);
 r.observe("Work/Codex weekly",80,week,4*h,14400);assert(r.size()==3);
 assert(r.matches_window("Work/Codex weekly",week-14400,4*h,0));
 assert(!r.matches_window("Work/Codex weekly",week,4*h,0)); // no sample matching current input
 r.observe("Work/Codex weekly",65,week-18000,5*h,0);assert(r.size()==1&&r.projection(65,5*h).state==E::Insufficient);
 r.observe("Work/Codex weekly",100,week,6*h,0);assert(r.size()==1); // new boundary
 r.observe("Work/Codex weekly",100,week-7200,8*h,0);r.observe("Work/Codex weekly",100,week-14400,10*h,0);assert(r.projection(100,10*h).state==E::NoMeasuredChange);
 r.observe("Work/Codex weekly",0,week-18000,11*h,0);assert(r.projection(0,11*h).state==E::Exhausted);
 r.clear();assert(!r.size());
 r.observe("Work/Codex weekly",99,86400,0,0);r.observe("Work/Codex weekly",98,86400-7200,2*h,0);r.observe("Work/Codex weekly",97,86400-14400,4*h,0);assert(r.projection(97,4*h).state==E::ThroughReset);
 r.clear();for(unsigned i=0;i<28;++i)r.observe("Work/Codex weekly",100-i,week-i*3600,i*h,0);assert(r.size()==25&&r.point(0).percent==97&&r.point(24).percent==73);
 assert(!QuietSignal{}.available()&&!QuietSignal{}.complete());assert((QuietSignal{0,3}.complete()));assert((QuietSignal{5,2}.available()&&!QuietSignal{5,2}.complete()));
 using namespace wisp::shell::dotdock;
 for(int delay:idle_delays_s){
   assert(idle_card_delay_ms(delay)==unsigned(delay)*1000);
   assert(!idle_can_start(delay,0,unsigned(delay)*1000-1));
   assert(idle_can_start(delay,0,unsigned(delay)*1000));
   assert(!idle_can_start(delay,delay,unsigned(delay)*1000));
   assert(idle_can_start(delay,delay+5,unsigned(delay)*1000));
   assert(!idle_can_start(delay,delay+4,unsigned(delay)*1000));
 }
 assert(idle_card_delay_ms(0)==120000&&idle_card_delay_ms(-1)==120000);
 assert(idle_remaining_ms(30,30000)==0&&idle_remaining_ms(0,50000)==UINT32_MAX);
 std::cout<<"PASS runway source validation, duplicate/restored sample, genuine decreasing trend, stale and reset, no-change, exhaustion, bound, and idle timing\n";
}
