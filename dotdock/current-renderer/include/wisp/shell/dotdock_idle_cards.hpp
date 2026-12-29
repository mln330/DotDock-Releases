#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include "wisp/base/json.hpp"
#include "wisp/shell/dotdock_daily.hpp"
namespace wisp::shell::dotdock {
// These are local presentation preferences, NOT owner data grants.
constexpr unsigned IdleAttention=1,IdleWork=2,IdleAllowance=4,IdleCountdown=8,IdleCatchup=16,IdleTrend=32,IdlePublic=64;
constexpr unsigned IdleDefault=IdleAttention|IdleWork|IdleAllowance|IdleCatchup,IdleMask=127;
constexpr uint64_t IdleDay=86400000ULL,IdleHour=3600000ULL;
enum class IdleKind {Clock,Metric,Trend,Headline,Idea,Countdown,Catchup,Urgent};
struct IdleDayPoint { std::string date;uint64_t start=0,end=0;int opened=-1,closed=-1; };
struct IdleCard {
 IdleKind kind=IdleKind::Clock;std::string id,title,value,detail,source;
 uint64_t observed=0,expires=0,mono_expires=0,published=0;
 int meter=-1;bool alert=false,recorded=false;
 std::array<IdleDayPoint,7> days{};
};
inline bool idle_exact(const Value& v,std::initializer_list<std::string_view> keys){
 if(v.type()!=Value::Type::Map||v.as_map().size()!=keys.size())return false;
 for(auto k:keys)if(!v.find(k))return false;
 return true;
}
inline bool idle_text(const Value* v,size_t max){
 if(!v||v->type()!=Value::Type::String)return false;
 const auto& s=v->as_string();if(s.empty()||s.size()>max||s.front()==' '||s.back()==' ')return false;
 std::string lower;lower.reserve(s.size());for(size_t i=0;i<s.size();){unsigned char c=s[i];if(c<32||c==127||c=='<'||c=='>'||c=='{'||c=='}'||c=='['||c==']'||c=='@')return false;
  if(c<128){lower+=c>='A'&&c<='Z'?char(c+32):char(c);++i;continue;}
  size_t bad=0,n=json_detail::utf8_sequence(s,i,&bad);if(!n)return false;
  uint32_t cp=c&((1u<<(7-n))-1);for(size_t j=1;j<n;++j)cp=(cp<<6)|(uint8_t(s[i+j])&0x3f);
  if((cp>=0x80&&cp<=0x9f)||cp==0x00ad||cp==0x061c||cp==0x180e||cp==0xfeff||(cp>=0x200b&&cp<=0x200f)||(cp>=0x202a&&cp<=0x202e)||(cp>=0x2060&&cp<=0x206f)||(cp>=0xe000&&cp<=0xf8ff)||(cp>=0xfff9&&cp<=0xffff)||(cp>=0xf0000&&cp<=0x10ffff))return false;
  lower.append(s,i,n);i+=n;
 }
 // Strictly reject obvious link/markup/secrets in the display boundary.
 for(auto token:{"://","https:","http:","www.","javascript:","file:","data:","mailto:","sk-"})if(lower.find(token)!=std::string::npos)return false;
 for(auto token:{"password","api_key","api-key","api key","access_token","access-token","access token","private_key","private-key","private key","bearer"}){
  size_t p=0;while((p=lower.find(token,p))!=std::string::npos){p+=std::char_traits<char>::length(token);size_t q=p;while(q<lower.size()&&lower[q]==' ')++q;if(q<lower.size()&&(lower[q]==':'||lower[q]=='='))return false;}
 }
 unsigned hexrun=0;for(char c:lower){hexrun=(c>='0'&&c<='9')||(c>='a'&&c<='f')?hexrun+1:0;if(hexrun>=32)return false;}
 // IPv4-like strings (regardless of validity) are not supported glance text.
 for(size_t i=0;i<lower.size();++i)if(lower[i]>='0'&&lower[i]<='9'&&(i==0||!(lower[i-1]>='0'&&lower[i-1]<='9'))){size_t j=i;unsigned parts=0;for(;parts<4;++parts){size_t k=j;while(j<lower.size()&&lower[j]>='0'&&lower[j]<='9')++j;if(j==k||j-k>3)break;if(parts==3)return false;if(j==lower.size()||lower[j]!='.')break;++j;}}

 return true;
}
inline bool idle_int(const Value* v,int64_t lo,int64_t hi){return v&&v->type()==Value::Type::Int&&v->as_int()>=lo&&v->as_int()<=hi;}
inline bool idle_timestamp(const Value* v){return idle_int(v,1577836800000LL,4102444799999LL);}
inline bool idle_date(std::string_view s,int64_t& days){
 if(s.size()!=10)return false;
 int64_t seconds=0;if(!scheduled_utc(std::string(s)+" 00:00 UTC",seconds))return false;days=seconds/86400;return true;
}
inline bool idle_topic(std::string_view s){for(auto t:{"technology","making","science","outdoors","books","sports","general"})if(s==t)return true;return false;}
inline bool idle_timezone(std::string_view s){if(s=="UTC"||s=="PT")return true;if(s.empty()||s.size()>48)return false;unsigned slash=0;bool part=false;for(char c:s){if(c=='/'){if(!part||++slash>2)return false;part=false;}else if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='+'||c=='-')part=true;else return false;}return part&&slash>=1;}
inline void idle_wipe(IdleCard& c){for(auto* s:{&c.id,&c.title,&c.value,&c.detail,&c.source})for(volatile char& b:*s)b=0;for(auto& d:c.days)for(volatile char& b:d.date)b=0;c={};}
class IdleFeed {
public:
 void clear(){for(auto& c:cards_)idle_wipe(c);count_=0;clock_=mono_=0;}
 // Only callable with cryptographically authenticated and committed envelope metadata.
 // This parser adds a separate strict render schema; it does not authenticate an envelope.
 bool accept(std::string_view raw,uint64_t issued,uint64_t expires,uint64_t wall,uint64_t mono,unsigned mask){
  clear();if(raw.empty()||raw.size()>4096||issued<1577836800000ULL||issued>=4102444800000ULL||!wall||issued>wall||expires<=wall||expires<=issued||expires>=4102444800000ULL||expires-issued>2*IdleHour)return false;
  auto parsed=from_json(raw,6);if(!parsed)return false;const auto& doc=parsed.value();if(!idle_exact(doc,{"version","cards"})||!idle_int(doc.find("version"),1,1))return false;
  const auto* list=doc.find("cards");if(!list||list->type()!=Value::Type::List||list->as_list().size()>cards_.size())return false;
  std::array<std::string,6> ids{};std::array<uint64_t,6> semantics{};unsigned n=0,trend=0,recorded=0,metric_count=0,headline=0,idea=0;
  const auto reject=[&](){clear();return false;};
  for(const auto& x:list->as_list()){
   const auto id=x.find("id"),kind=x.find("kind"),obs=x.find("observed_ms"),exp=x.find("expires_ms");
   if(!idle_text(id,16)||id->as_string().size()!=16||!idle_text(kind,8)||!idle_timestamp(obs)||!idle_timestamp(exp))return reject();
   const auto& key=id->as_string();for(char c:key)if(!((c>='a'&&c<='f')||(c>='0'&&c<='9')))return reject();
   if(std::find(ids.begin(),ids.begin()+n,key)!=ids.begin()+n)return reject();
   ids[n++]=key;
   IdleCard c;c.id=key;c.observed=uint64_t(obs->as_int());c.expires=uint64_t(exp->as_int());
   if(c.observed>issued||c.expires<=issued)return reject();
   unsigned required=0;uint64_t item_key=0;const auto& k=kind->as_string();
   if(k=="trend"){
    if(!idle_exact(x,{"id","kind","observed_ms","expires_ms","metric","tz","days"})||c.expires-c.observed>2*IdleHour)return reject();
    const auto metric=x.find("metric"),tz=x.find("tz"),days=x.find("days");
    if(!idle_text(metric,32)||(metric->as_string()!="action-lifecycle"&&metric->as_string()!="recorded-work-completions")||!idle_text(tz,48)||!idle_timezone(tz->as_string())||!days||days->type()!=Value::Type::List||days->as_list().size()!=7)return reject();
    c.recorded=metric->as_string()=="recorded-work-completions";if(c.recorded?++recorded>1:++trend>1)return reject();
    uint64_t previous_end=0;int64_t previous_date=0;unsigned i=0;
    for(const auto& d:days->as_list()){
     if(!idle_exact(d,{"date","start_ms","end_ms","opened","closed"}))return reject();
     auto date=d.find("date"),start=d.find("start_ms"),end=d.find("end_ms"),opened=d.find("opened"),closed=d.find("closed");int64_t day=0;
     if(!idle_text(date,10)||!idle_date(date->as_string(),day)||!idle_timestamp(start)||!idle_timestamp(end)||!opened||!closed)return reject();
     const auto a=uint64_t(start->as_int()),b=uint64_t(end->as_int());if(b<=a||b-a<23*IdleHour||b-a>25*IdleHour||(b-a)%IdleHour||(i&&(a!=previous_end||day!=previous_date+1)))return reject();
     if(tz->as_string()=="UTC"&&(a!=uint64_t(day)*IdleDay||b-a!=IdleDay))return reject();
     if(tz->as_string()=="PT"){int64_t day_start=0;if(!scheduled_utc(date->as_string()+" 00:00 PT",day_start)||a!=uint64_t(day_start)*1000)return reject();}
     if(c.recorded){if(!opened->is_null()||(!closed->is_null()&&!idle_int(closed,0,9999)))return reject();}
     else if((opened->is_null())!=(closed->is_null())||(!opened->is_null()&&(!idle_int(opened,0,9999)||!idle_int(closed,0,9999))))return reject();
     c.days[i++]={date->as_string(),a,b,opened->is_null()?-1:int(opened->as_int()),closed->is_null()?-1:int(closed->as_int())};previous_date=day;previous_end=b;
    }
    if(c.observed<c.days.back().start||c.observed>=c.days.back().end)return reject();
    c.kind=IdleKind::Trend;c.title=c.recorded?"RECORDED COMPLETIONS":"DAY IN MOTION";c.source=tz->as_string();required=IdleTrend;
   }else if(k=="metric"){
    if(++metric_count>1||!idle_exact(x,{"id","kind","observed_ms","expires_ms","metric","value"})||c.expires-c.observed>2*IdleHour)return reject();
    auto metric=x.find("metric"),value=x.find("value");if(!idle_text(metric,32)||metric->as_string()!="open-user-actions"||!idle_int(value,0,9999))return reject();
    c.kind=IdleKind::Metric;c.title="OPEN ACTION ITEMS";c.value=std::to_string(value->as_int());c.detail="User-owned · current snapshot";required=IdleTrend;
   }else if(k=="headline"){
    if(++headline>2||!idle_exact(x,{"id","kind","observed_ms","expires_ms","topic","headline","why","publisher","published_ms"})||c.expires-c.observed>12*IdleHour)return reject();
    auto topic=x.find("topic"),title=x.find("headline"),why=x.find("why"),publisher=x.find("publisher"),pub=x.find("published_ms");
    if(!idle_text(topic,16)||!idle_topic(topic->as_string())||!idle_text(title,100)||!idle_text(why,88)||!idle_text(publisher,32)||!idle_timestamp(pub))return reject();
    c.published=uint64_t(pub->as_int());if(c.published>c.observed||c.observed-c.published>IdleDay||c.expires-c.published>IdleDay)return reject();
    item_key=daily_hash({k,title->as_string(),publisher->as_string(),std::to_string(c.published)});c.kind=IdleKind::Headline;c.title="WORTH A LOOK";c.value=title->as_string();c.detail=why->as_string();c.source=publisher->as_string();required=IdlePublic;
   }else if(k=="idea"){
    if(++idea>2||!idle_exact(x,{"id","kind","observed_ms","expires_ms","topic","title","detail"})||c.expires-c.observed>IdleDay)return reject();
    auto topic=x.find("topic"),title=x.find("title"),detail=x.find("detail");
    if(!idle_text(topic,16)||!idle_topic(topic->as_string())||!idle_text(title,72)||!idle_text(detail,100))return reject();
    item_key=daily_hash({k,topic->as_string(),title->as_string(),detail->as_string()});c.kind=IdleKind::Idea;c.title="IDEA FOR YOU";c.value=title->as_string();c.detail=detail->as_string();c.source="Suggestion";required=IdlePublic;
   }else return reject();
   if(item_key){if(std::find(semantics.begin(),semantics.begin()+n-1,item_key)!=semantics.begin()+n-1)return reject();semantics[n-1]=item_key;}
   const auto effective=std::min(c.expires,expires);
   if(effective<=wall||!(mask&required)){idle_wipe(c);continue;}
   c.expires=effective;c.mono_expires=mono+(effective-wall);cards_[count_++]=std::move(c);
  }
  clock_=wall;mono_=mono;return true;
 }
 uint64_t trusted_wall(uint64_t mono) const {return clock_&&mono>=mono_&&mono-mono_<=2*IdleHour?clock_+mono-mono_:0;}
 size_t size()const{return count_;}
 const IdleCard* get(size_t i)const{return i<count_?&cards_[i]:nullptr;}
 void prune(uint64_t wall,uint64_t mono,unsigned mask){
  for(size_t i=0;i<count_;){const auto& c=cards_[i];const auto bit=c.kind==IdleKind::Trend||c.kind==IdleKind::Metric?IdleTrend:IdlePublic;
   // Trusted clock lost or day changed: never show old "today" values or stale public cards.
   if(!wall||wall<c.observed||wall>=c.expires||mono>=c.mono_expires||!(mask&bit)||(c.kind==IdleKind::Trend&&wall>=c.days.back().end)){
    idle_wipe(cards_[i]);for(size_t j=i;j+1<count_;++j)cards_[j]=std::move(cards_[j+1]);cards_[--count_]={};
   }else ++i;
  }
 }
private: std::array<IdleCard,6> cards_{};size_t count_=0;uint64_t clock_=0,mono_=0;
};
} // namespace wisp::shell::dotdock
