#include "wisp/shell/dotdock_daily.hpp"
#include <cassert>
#include <iostream>
using namespace wisp::shell::dotdock;
int main(){
 DailyHistory h;DailySnapshot a{},b{};
 a[0]=daily_list(true,{daily_hash({"A","B"}),daily_hash({"C","D"})});
 b[0]=daily_list(true,{daily_hash({"C","D"}),daily_hash({"A","B"})});
 h.observe(a);assert(h.available()&&h.comparable(0)&&!h.changes());h.observe(b);assert(!h.changes());
 b[0]=daily_list(true,{daily_hash({"A","C"})});h.observe(b);assert(h.changed(0)&&h.changes()==1&&h.newly_listed(0,daily_hash({"A","C"}))&&h.removed_or_replaced(0));
 h.observe(b);assert(h.changes()==1);h.mark_seen();assert(!h.changes());
 b[0]={};h.observe(b);assert(!h.available()&&!h.comparable(0)&&!h.changes());
 h.observe(a);assert(!h.changes());h.clear();assert(!h.available());
 h.observe_brief("Project status","today","Wrong source",100);assert(h.size()==0);
 h.observe_brief("DotDock morning briefing","Dec 28 · 6:03 AM PT · scheduled briefing","Report one",100);
 h.observe_brief("DotDock morning briefing","Dec 28 · 6:03 AM PT · scheduled briefing","Duplicate",200);
 assert(h.size()==1&&h.brief(0)->observed_ms==100&&h.brief(0)->detail=="Report one");
 h.mark_read(0);assert(h.brief(0)->read);
 h.observe_brief("DotDock evening briefing","Dec 28 · 6:03 PM PT · scheduled briefing","Report two",300);
 assert(h.size()==2&&h.brief(1)->read&&!h.brief(0)->read);
 h.observe_brief("DotDock morning briefing","Dec 29 · 6:08 AM PT · scheduled briefing","Report three",400);
 assert(h.size()==2&&h.brief(1)->detail=="Report two"&&h.brief(0)->detail=="Report three");
 assert(h.prune(86400300)&&h.size()==1);
 h.observe_brief("DotDock evening briefing","Dec 28 · 6:03 PM PT · scheduled briefing","Repeated expired",86400301);assert(h.size()==1);
 h.observe_brief("DotDock morning briefing","Dec 28 · 6:03 AM PT · scheduled briefing","Repeated displaced",86400302);assert(h.size()==1);
 h.expire();assert(h.size()==0&&!h.available());
 h.observe_brief("DotDock morning briefing","Dec 29 · 6:08 AM PT · scheduled briefing","Repeated after TTL gap",86400401);assert(h.size()==0);
 h.observe_brief("DotDock evening briefing","Dec 29 · 6:03 PM PT · scheduled briefing","New source timestamp",86400402);assert(h.size()==1);
 h.clear_briefs();h.observe_brief("DotDock evening briefing","Dec 29 · 6:03 PM PT · scheduled briefing","Explicit clear allows re-observe",86400403);assert(h.size()==1);
 h.clear();assert(h.size()==0&&!h.available());
 int64_t t=0;
 assert(scheduled_utc("2026-12-29 07:00 PT",t)&&t==1798556400);
 assert(scheduled_utc("2026-12-29 15:00 UTC",t)&&t==1798556400);
 assert(scheduled_utc("2026-07-01 08:00 PT",t));int64_t summer=t;
 assert(scheduled_utc("2026-07-01 15:00 UTC",t)&&t==summer);
 assert(!scheduled_utc("2026-03-08 02:30 PT",t));assert(!scheduled_utc("2026-11-01 01:30 PT",t));
 assert(!scheduled_utc("2026-02-29 12:00 PT",t));assert(scheduled_utc("2028-02-29 12:00 PT",t));
 assert(!scheduled_utc("2026-12-29 25:00 PT",t));assert(!scheduled_utc("Today, 7 AM",t));
 std::cout<<"PASS local distinct snapshots, null scopes, actual brief dedupe/retention, and DST-aware reminder comparison\n";
}
