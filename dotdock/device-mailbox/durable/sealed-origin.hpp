#pragma once
#include "sealed-store.hpp"
#include "durable-native-client.hpp"
namespace ddprod {
// Separate hardware-sealed selected Site origin. No URL path, credentials,
// account tokens or network configuration. v1 of this record is fixed-sized.
inline bool ownerGatewayOrigin(std::string_view s){return siteOrigin(s)&&s.find("dotdock-device-link-commissioning")==s.npos&&s.find("dotdock-display-test-lab")==s.npos;}
using OriginRecord=std::array<uint8_t,4+1+160>;
class OriginStore {
 SealedRecords& records_;
 ProtectedStore& links_;
 Crypto crypto_;
 bool save(std::string_view origin){
  if(!ownerGatewayOrigin(origin))return false;
  OriginRecord r{};r[0]='D';r[1]='D';r[2]='O';r[3]=1;r[4]=uint8_t(origin.size());
  std::copy(origin.begin(),origin.end(),r.begin()+5);
  const bool ok=records_.replace("dd_origin_s1",r);wipe(r);return ok;
 }
 bool matches(const Link& l,std::string_view origin){
  Key digest{};const bool ok=crypto_.digest&&crypto_.digest(origin,digest)&&nonzero(digest)&&l.site==digest;wipe(digest);return ok;
 }
 public:
 OriginStore(SealedRecords& r,ProtectedStore& l,Crypto c):records_(r),links_(l),crypto_(std::move(c)){}
 LoadResult load(std::string& origin){
  origin.clear();OriginRecord r{};const auto found=records_.load("dd_origin_s1",r);
  if(found!=LoadResult::Found){wipe(r);return found;}
  const size_t len=r[4];bool valid=r[0]=='D'&&r[1]=='D'&&r[2]=='O'&&r[3]==1&&len>0&&len<=160;
  if(valid){std::string raw(reinterpret_cast<const char*>(r.data()+5),len);valid=ownerGatewayOrigin(raw)&&!nonzero(std::span<const uint8_t>(r).subspan(5+len));if(valid)origin=std::move(raw);}
  wipe(r);return valid?LoadResult::Found:LoadResult::Error;
 }
 // Boot migration protects previously installed source: if there is an
 // existing link (normal or pending revoke), never replace its site binding.
 // Missing origin record is migrated only when the exact configured default
 // digest matches that old sealed link, and migration persists successfully.
 bool resolve(std::string_view configuredDefault,std::string& selected){
  if(!configuredDefault.empty()&&!ownerGatewayOrigin(configuredDefault))return false;
  const auto saved=load(selected);if(saved==LoadResult::Error)return false;
  Record raw{};const auto linkResult=links_.load(raw);Link link;
  const bool decodeOk=linkResult!=LoadResult::Found||decode(raw,link);wipe(raw);
  if(!decodeOk||linkResult==LoadResult::Error)return false;
  if(saved==LoadResult::Missing)selected=configuredDefault;
  if(linkResult==LoadResult::Found){
   if(selected.empty()||!matches(link,selected)){selected.clear();return false;}
   if(saved==LoadResult::Missing&&!save(selected)){selected.clear();return false;}
  }
  return true;
 }
 // Called only after explicit physical confirmation, when no enrollment or
 // revoke is in progress. Independently recheck absence of any sealed link.
 bool select(std::string_view origin){
  if(!ownerGatewayOrigin(origin))return false;
  std::string prior;if(load(prior)==LoadResult::Error)return false;
  Record raw{};const auto existing=links_.load(raw);wipe(raw);
  if(existing!=LoadResult::Missing)return false;
  return save(origin);
 }
};
}
