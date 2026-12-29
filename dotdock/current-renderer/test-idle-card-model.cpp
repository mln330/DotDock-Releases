#include "wisp/shell/dotdock_idle_cards.hpp"
#include <cassert>
#include <iostream>
using namespace wisp::shell::dotdock;
static constexpr uint64_t wall=1798552800000ULL;
static const std::string valid=R"({"version":1,"cards":[{"id":"1a2b3c4d5e6f7788","kind":"trend","observed_ms":1798552700000,"expires_ms":1798556400000,"metric":"action-lifecycle","tz":"PT","days":[{"date":"2026-12-23","start_ms":1798012800000,"end_ms":1798099200000,"opened":null,"closed":null},{"date":"2026-12-24","start_ms":1798099200000,"end_ms":1798185600000,"opened":2,"closed":1},{"date":"2026-12-25","start_ms":1798185600000,"end_ms":1798272000000,"opened":0,"closed":0},{"date":"2026-12-26","start_ms":1798272000000,"end_ms":1798358400000,"opened":3,"closed":2},{"date":"2026-12-27","start_ms":1798358400000,"end_ms":1798444800000,"opened":1,"closed":2},{"date":"2026-12-28","start_ms":1798444800000,"end_ms":1798531200000,"opened":3,"closed":4},{"date":"2026-12-29","start_ms":1798531200000,"end_ms":1798617600000,"opened":2,"closed":3}]},{"id":"2a2b3c4d5e6f7788","kind":"headline","observed_ms":1798552700000,"expires_ms":1798556400000,"topic":"making","headline":"Public fixture headline","why":"Public reason it matters","publisher":"Fixture publisher","published_ms":1798549200000},{"id":"3a2b3c4d5e6f7788","kind":"idea","observed_ms":1798552700000,"expires_ms":1798556400000,"topic":"making","title":"Try a small calibration coupon","detail":"Test the fit before printing the whole part"}]})";
static std::string replace(std::string f,std::string_view a,std::string_view b){auto p=f.find(a);assert(p!=std::string::npos);f.replace(p,a.size(),b);return f;}
int main(){
 IdleFeed feed;auto accept=[&](std::string_view s,unsigned mask=127){return feed.accept(s,wall,wall+2*IdleHour,wall,1000,mask);};
 assert(accept(valid)&&feed.size()==3&&feed.get(0)->days[0].opened==-1&&feed.get(0)->days[2].opened==0&&feed.get(0)->days[6].closed==3);
 assert(accept(valid,IdleTrend)&&feed.size()==1);assert(accept(valid,IdlePublic)&&feed.size()==2);assert(accept(valid,IdleDefault)&&feed.size()==0);
 assert(accept(valid));feed.prune(wall+IdleHour,1001,127);assert(feed.size()==0);
 assert(accept(valid));feed.prune(wall,1000+IdleHour,127);assert(feed.size()==0);
 assert(accept(valid));feed.prune(0,1001,127);assert(feed.size()==0);
 assert(accept(valid));feed.prune(wall,1001,IdleTrend);assert(feed.size()==1);feed.clear();assert(feed.size()==0);
 for(const auto& bad:{replace(valid,"\"closed\":null","\"closed\":0"),replace(valid,"\"opened\":2","\"opened\":10000"),replace(valid,"2026-12-24","2026-12-31"),replace(valid,"1798099200000","1798099200001"),replace(valid,"\"tz\":\"PT\"","\"tz\":\"fake\""),replace(valid,"action-lifecycle","private-counts"),replace(valid,"Fixture publisher","https://bad.example"),replace(valid,"Fixture publisher","key@example"),replace(valid,"\"topic\":\"making\"","\"topic\":\"secret\""),replace(valid,"2a2b3c4d5e6f7788","1a2b3c4d5e6f7788"),replace(valid,"\"kind\":\"idea\"","\"kind\":\"unknown\""),replace(valid,"\"title\":\"Try a small calibration coupon\"","\"title\":\"Try an idea\",\"action\":\"send\""),replace(valid,"1798552700000","1798552800001")}){assert(!accept(bad)&&feed.size()==0);}
 auto recorded=replace(valid,"action-lifecycle","recorded-work-completions");
 for(size_t at=0;(at=recorded.find("\"opened\":",at))!=std::string::npos;){at+=9;auto end=recorded.find(',',at);recorded.replace(at,end-at,"null");}
 assert(accept(recorded)&&feed.size()==3&&feed.get(0)->recorded&&feed.get(0)->days[6].opened==-1&&feed.get(0)->days[6].closed==3);
 assert(!accept(replace(recorded,"\"opened\":null","\"opened\":1")));
 const std::string metric=R"({"version":1,"cards":[{"id":"4a2b3c4d5e6f7788","kind":"metric","observed_ms":1798552700000,"expires_ms":1798556400000,"metric":"open-user-actions","value":5}]})";
 assert(accept(metric,IdleTrend)&&feed.size()==1&&feed.get(0)->value=="5");assert(accept(metric,IdlePublic)&&feed.size()==0);assert(!accept(replace(metric,"open-user-actions","open-all")));
 assert(!accept(replace(metric,"\"value\":5","\"value\":10000")));
 assert(accept(R"({"version":1,"cards":[]})")&&feed.size()==0);
 assert(!accept(replace(valid,"Fixture publisher","private-key = secret")));
 assert(!accept(replace(valid,"Fixture publisher","http:secret")));
 assert(!accept(replace(valid,"Fixture publisher","192.168.1.1")));
 assert(!accept(replace(valid,"Fixture publisher","0123456789abcdef0123456789abcdef")));
 assert(!accept(replace(valid,"1798556400000","1798552750000"))); // expires before issuance
 assert(!accept(replace(valid,"1798549200000","1798467000000"))); // headline exceeds publication age window
 assert(!feed.accept(valid,wall,wall+2*IdleHour+1,wall,1000,127));assert(!feed.accept(valid,wall,wall,wall,1000,127));assert(!feed.accept(valid,wall+1,wall+IdleHour,wall,1000,127));
 std::cout<<"PASS bounded idle cards strict render schema, seven-day zero vs unknown, paired-count limits, expiry and category pruning, no arbitrary actions\n";
}
