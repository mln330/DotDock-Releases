#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <string>
#include <string_view>
#include <vector>
namespace wisp::shell::dotdock {
// UI-owned local comparison of bounded authenticated snapshots, not all account activity.
struct DailyObservation { bool supplied=false; uint64_t hash=0; std::array<uint64_t,12> rows{}; unsigned count=0; };
using DailySnapshot=std::array<DailyObservation,5>;
inline uint64_t daily_hash(std::initializer_list<std::string_view> fields){
 uint64_t h=14695981039346656037ULL;
 for(auto s:fields){for(unsigned char c:s){h^=c;h*=1099511628211ULL;}h^=0xff;h*=1099511628211ULL;}
 return h;
}
inline DailyObservation daily_list(bool supplied,std::vector<uint64_t> rows){
 if(!supplied||rows.size()>12)return {};
 std::sort(rows.begin(),rows.end());DailyObservation result;result.supplied=true;result.hash=14695981039346656037ULL;
 for(auto v:rows){result.hash^=v;result.hash*=1099511628211ULL;result.rows[result.count++]=v;}return result;
}
struct ArchivedBrief{std::string title,summary,detail;uint64_t observed_ms=0;bool read=false;};
class DailyHistory{
public:
 void clear(){current_={};seen_={};clear_briefs();}
 void expire(){current_={};seen_={};discard_briefs();}
 void observe(const DailySnapshot& now){
  for(size_t i=0;i<now.size();++i)if(!now[i].supplied||!current_[i].supplied)seen_[i]=now[i];
  current_=now;
 }
 bool available()const{return std::any_of(current_.begin(),current_.end(),[](auto x){return x.supplied;});}
 bool comparable(size_t i)const{return i<current_.size()&&current_[i].supplied&&seen_[i].supplied;}
 bool changed(size_t i)const{return comparable(i)&&current_[i].hash!=seen_[i].hash;}
 bool newly_listed(size_t i,uint64_t row)const{
  if(!changed(i))return false;
  const auto& before=seen_[i];
  return std::find(before.rows.begin(),before.rows.begin()+before.count,row)==before.rows.begin()+before.count;
 }
 bool removed_or_replaced(size_t i)const{
  if(!changed(i))return false;
  const auto& before=seen_[i];const auto& after=current_[i];
  for(unsigned j=0;j<before.count;++j)if(std::find(after.rows.begin(),after.rows.begin()+after.count,before.rows[j])==after.rows.begin()+after.count)return true;
  return false;
 }
 unsigned changes()const{unsigned n=0;for(size_t i=0;i<current_.size();++i)n+=changed(i);return n;}
 void mark_seen(){seen_=current_;}
 void clear_briefs(){discard_briefs();brief_ids_={};brief_id_count_=brief_id_next_=0;}
 bool prune(uint64_t now){
  bool change=false;for(size_t i=0;i<count_;){
   if(now<briefs_[i].observed_ms||now-briefs_[i].observed_ms>=86400000ULL){
    wipe(briefs_[i]);for(size_t j=i;j+1<count_;++j)briefs_[j]=std::move(briefs_[j+1]);
    briefs_[--count_]={};change=true;
   }else ++i;
  }return change;
 }
 void observe_brief(std::string_view title,std::string_view summary,std::string_view detail,uint64_t now){
  // Source labels from the approved actual scheduled project report publisher.
  if((title!="DotDock morning briefing"&&title!="DotDock evening briefing")||
     !summary.ends_with("scheduled briefing")||summary.size()>140||detail.empty()||detail.size()>1024)return;
  prune(now);const auto id=daily_hash({title,summary});
  // Remember recent delivered identities after text expires or is displaced.
  // Repeated live snapshots must not renew an old briefing archive entry.
  if(std::find(brief_ids_.begin(),brief_ids_.begin()+brief_id_count_,id)!=brief_ids_.begin()+brief_id_count_)return;
  brief_ids_[brief_id_next_]=id;brief_id_next_=(brief_id_next_+1)%brief_ids_.size();
  brief_id_count_=std::min(brief_id_count_+1,brief_ids_.size());
  if(count_==briefs_.size())wipe(briefs_.back());else ++count_;
  for(size_t i=count_-1;i>0;--i)briefs_[i]=std::move(briefs_[i-1]);
  briefs_[0]={std::string(title),std::string(summary),std::string(detail),now,false};
 }
 size_t size()const{return count_;}
 const ArchivedBrief* brief(size_t i)const{return i<count_?&briefs_[i]:nullptr;}
 void mark_read(size_t i){if(i<count_)briefs_[i].read=true;}
private:
 static void wipe(ArchivedBrief& b){for(auto* s:{&b.title,&b.summary,&b.detail})for(volatile char& c:*s)c=0;b={};}
 void discard_briefs(){for(auto& b:briefs_)wipe(b);count_=0;}
 DailySnapshot current_{},seen_{};
 std::array<uint64_t,32> brief_ids_{};size_t brief_id_count_=0,brief_id_next_=0;
 // Two reports, at most 2.4 KiB text. No flash or cross-device sync.
 std::array<ArchivedBrief,2> briefs_{};size_t count_=0;
};
// Exact UTC or Pacific local time using post-2007 US DST rules.
// Ambiguous repeated and skipped local hours cannot be compared safely.
inline int64_t daily_days(int y,unsigned m,unsigned d){
 y-=m<=2;const int era=(y>=0?y:y-399)/400;const unsigned yoe=unsigned(y-era*400);
 const unsigned doy=(153*(m>2?m-3:m+9)+2)/5+d-1;
 return int64_t(era)*146097+yoe*365+yoe/4-yoe/100+doy-719468;
}
inline bool scheduled_utc(std::string_view s,int64_t& out){
 if((s.size()!=19&&s.size()!=20)||s[4]!='-'||s[7]!='-'||s[10]!=' '||s[13]!=':'||s[16]!=' ')return false;
 auto number=[](std::string_view v){int n=0;for(char c:v){if(c<'0'||c>'9')return -1;n=n*10+c-'0';}return n;};
 const int y=number(s.substr(0,4)),m=number(s.substr(5,2)),d=number(s.substr(8,2)),h=number(s.substr(11,2)),min=number(s.substr(14,2));
 if(y<2007||y>2099||m<1||m>12||d<1||h<0||h>23||min<0||min>59)return false;
 int md[]={31,28,31,30,31,30,31,31,30,31,30,31};if(y%4==0&&(y%100!=0||y%400==0))md[1]=29;if(d>md[m-1])return false;
 int offset=0;
 if(s.substr(17)=="PT"){
  auto sunday=[&](unsigned month){int dow=int((daily_days(y,month,1)+4)%7);return 1+(7-dow)%7;};
  const int march=sunday(3)+7,nov=sunday(11);
  if((m==3&&d==march&&h==2)||(m==11&&d==nov&&h==1))return false;
  bool dst=(m>3&&m<11)||(m==3&&(d>march||(d==march&&h>=3)))||(m==11&&(d<nov||(d==nov&&h==0)));
  offset=dst?7:8;
 }else if(s.substr(17)!="UTC")return false;
 out=daily_days(y,m,d)*86400+int64_t(h+offset)*3600+min*60;return true;
}
} // namespace wisp::shell::dotdock
