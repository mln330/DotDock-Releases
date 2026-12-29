#pragma once
// Portable persistent device credential record. Integrate only into production
// pairing state machine after both confirmations and an authenticated activation.
// No USB export/import or plaintext LAN viewing. No flash/eFuse changes here.
#include <array>
#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>
namespace ddprod {
using Key=std::array<uint8_t,32>;
using Id=std::array<uint8_t,16>;
using Record=std::array<uint8_t,4+16+32*4+8>;
inline void wipe(std::span<uint8_t> x){for(volatile uint8_t& b:x)b=0;}
inline bool nonzero(std::span<const uint8_t> x){uint8_t a=0;for(auto b:x)a|=b;return a!=0;}
struct Link {
 Id box{};Key owner{},site{},reader{},status{};uint64_t last=0;bool unlinkPending=false;
 Link()=default;Link(const Link&)=delete;Link& operator=(const Link&)=delete;
 ~Link(){clear();}
 void clear(){wipe(box);wipe(owner);wipe(site);wipe(reader);wipe(status);last=0;unlinkPending=false;}
};
// A platform implementation must prove protected-at-rest access and atomic
// replacement/erase before enabling real data. A normal unencrypted NVS
// partition is NOT a permissible implementation of this interface.
enum class LoadResult { Missing, Found, Error };
struct ProtectedStore {
 virtual bool available() const=0;
 virtual LoadResult load(Record&)=0; virtual bool replace(const Record&)=0;
 virtual bool erase()=0; virtual ~ProtectedStore()=default;
};
inline bool valid(const Link& l){return nonzero(l.box)&&nonzero(l.owner)&&nonzero(l.site)&&nonzero(l.reader)&&nonzero(l.status);}
inline bool encode(const Link& l,Record& b){
 if(!valid(l))return false;
 b={};b[0]='D';b[1]='D';b[2]='L';b[3]=l.unlinkPending?2:1;
 size_t off=4;auto put=[&](auto const& arr){std::copy(arr.begin(),arr.end(),b.begin()+off);off+=arr.size();};
 put(l.box);put(l.owner);put(l.site);put(l.reader);put(l.status);
 for(int i=7;i>=0;--i)b[off++]=uint8_t(l.last>>(8*i));
 return off==b.size();
}
inline bool decode(const Record& b,Link& l){
 l.clear();if(b[0]!='D'||b[1]!='D'||b[2]!='L'||(b[3]!=1&&b[3]!=2))return false;
 l.unlinkPending=b[3]==2;
 size_t off=4;auto get=[&](auto& arr){std::copy_n(b.begin()+off,arr.size(),arr.begin());off+=arr.size();};
 get(l.box);get(l.owner);get(l.site);get(l.reader);get(l.status);
 for(int i=0;i<8;++i)l.last=(l.last<<8)|b[off++];
 if(!valid(l)){l.clear();return false;}return true;
}
class DurableLink {
 ProtectedStore& storage_; Link link_; bool active_=false;
 bool persist(){Record record{};bool ok=storage_.available()&&encode(link_,record)&&storage_.replace(record);wipe(record);return ok;}
 public:
 explicit DurableLink(ProtectedStore& s):storage_(s){}
 bool canEnroll(){Record r{};const bool ok=!active_&&storage_.available()&&storage_.load(r)==LoadResult::Missing;wipe(r);return ok;}
 bool activate(const Link& confirmed,const Key& configuredSite){
  // The calling pairing state machine must authenticate the durable activation,
  // bind this exact site and owner, and verify the cryptographic confirmations.
  if(active_||!storage_.available()||!valid(confirmed)||confirmed.site!=configuredSite||confirmed.last!=0||confirmed.unlinkPending)return false;
  // Do not overwrite a provisioned record, even if this process was restarted.
  Record existing{};const auto found=storage_.load(existing);wipe(existing);if(found!=LoadResult::Missing)return false;
  link_.box=confirmed.box;link_.owner=confirmed.owner;link_.site=confirmed.site;link_.reader=confirmed.reader;link_.status=confirmed.status;link_.last=0;
  if(!persist()){link_.clear();return false;}return active_=true;
 }
 bool restore(const Key& configuredSite){
  active_=false;link_.clear();Record r{};
  bool ok=storage_.available()&&storage_.load(r)==LoadResult::Found&&decode(r,link_)&&link_.site==configuredSite;
  wipe(r);if(!ok){link_.clear();return false;}return active_=true;
 }
 // Persisted v2 flag disables every normal data/voice operation. Only the
 // dedicated unlink transaction may access this record until erase succeeds.
 bool active() const{return active_&&!link_.unlinkPending;}
 bool unlinkPending() const{return active_&&link_.unlinkPending;}
 const Link* linked() const{return active()?&link_:nullptr;}
 const Link* unlinkRecord() const{return unlinkPending()?&link_:nullptr;}
 bool markUnlinkPending(){
  if(unlinkPending())return true;
  if(!active())return false;
  link_.unlinkPending=true;
  if(!persist()){link_.unlinkPending=false;return false;}
  return true;
 }
 bool finishUnlink(){
  if(!unlinkPending()||!storage_.available()||!storage_.erase())return false;
  active_=false;link_.clear();return true;
 }
 // Invoke only after the encrypted envelope has been authenticated and validated,
 // before displaying plaintext. Failed persistence means no display.
 bool commitSequence(uint64_t seq){
  if(!active()||seq<=link_.last)return false;
  const auto old=link_.last;link_.last=seq;
  if(!persist()){link_.last=old;active_=false;link_.clear();return false;}
  return true;
 }
};
}
