#pragma once
#include "sealed-store.hpp"
#include <string>
namespace ddprod {
// Only authenticated, explicitly public voice replies may enter this store.
// Each independently sealed record is scoped to the exact owner, Site and box.
// A slot can retain its public title after its snapshot expires.
struct PinnedApp {
 std::string title,spec;
 uint64_t issued=0;
};
inline constexpr size_t AppSlots=3,AppSpecMax=3072,AppScopeSize=160,AppTitleMax=48;
inline constexpr uint64_t AppRetentionMs=86400000ULL;
inline constexpr size_t AppRecordSize=4+AppScopeSize+8+2+1+AppTitleMax+AppSpecMax;
using Apps=std::array<PinnedApp,AppSlots>;
inline bool appScope(std::string_view s){
 return s.size()==AppScopeSize&&std::all_of(s.begin(),s.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline bool freshApp(uint64_t issued,uint64_t now){return issued>=1600000000000ULL&&now>=issued&&now-issued<AppRetentionMs;}
inline std::string appKey(unsigned slot){return slot<AppSlots?"dd_app_"+std::to_string(slot)+"_s1":"";}
class PinnedAppStore {
 SealedRecords& records_;
 public:
 explicit PinnedAppStore(SealedRecords& records):records_(records){}
 bool hide(unsigned mask){if(mask>15)return false;const std::array<uint8_t,1> b{uint8_t(mask)};return records_.replace("dd_app_hide",b);}
 unsigned hidden(){std::array<uint8_t,1> b{};return records_.load("dd_app_hide",b)==LoadResult::Found&&b[0]<=15?b[0]:0;}
 bool save(unsigned slot,std::string_view scope,const PinnedApp& app){
  if(slot>=AppSlots||!appScope(scope)||app.title.empty()||app.title.size()>AppTitleMax||app.spec.size()>AppSpecMax||app.issued<1600000000000ULL)return false;
  std::vector<uint8_t> b(AppRecordSize);b[0]='D';b[1]='D';b[2]='A';b[3]=1;
  size_t i=4;std::copy(scope.begin(),scope.end(),b.begin()+i);i+=AppScopeSize;
  for(int shift=56;shift>=0;shift-=8)b[i++]=uint8_t(app.issued>>shift);
  b[i++]=uint8_t(app.spec.size()>>8);b[i++]=uint8_t(app.spec.size());b[i++]=uint8_t(app.title.size());
  std::copy(app.title.begin(),app.title.end(),b.begin()+i);i+=AppTitleMax;
  std::copy(app.spec.begin(),app.spec.end(),b.begin()+i);
  const bool ok=records_.replace(appKey(slot),b);wipe(b);return ok;
 }
 LoadResult load(unsigned slot,std::string_view scope,PinnedApp& app){
  app={};if(slot>=AppSlots||!appScope(scope))return LoadResult::Error;
  std::vector<uint8_t> b(AppRecordSize);const auto result=records_.load(appKey(slot),b);
  if(result!=LoadResult::Found){wipe(b);return result;}
  if(b[0]!='D'||b[1]!='D'||b[2]!='A'||b[3]!=1||!std::equal(scope.begin(),scope.end(),b.begin()+4)){wipe(b);return LoadResult::Error;}
  size_t i=4+AppScopeSize;uint64_t issued=0;for(unsigned k=0;k<8;++k)issued=(issued<<8)|b[i++];
  const size_t n=(size_t(b[i])<<8)|b[i+1];i+=2;const size_t titleLen=b[i++];
  if(issued<1600000000000ULL||n>AppSpecMax||!titleLen||titleLen>AppTitleMax){wipe(b);return LoadResult::Error;}
  app.title.assign(reinterpret_cast<const char*>(b.data()+i),titleLen);i+=AppTitleMax;
  app.spec.assign(reinterpret_cast<const char*>(b.data()+i),n);app.issued=issued;wipe(b);return LoadResult::Found;
 }
 bool remove(unsigned slot){return slot<AppSlots&&records_.erase(appKey(slot));}
 bool clear(){bool ok=true;for(unsigned i=0;i<AppSlots;++i)ok=remove(i)&&ok;return ok;}
};
}
