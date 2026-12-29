#include "native-event-site.hpp"
#include "native-client.hpp"
#include "esp_random.h"
#include "esp_timer.h"
#include "psa/crypto.h"
namespace ddmail {
namespace {
std::string hx(std::span<const uint8_t> a){std::string s;const char* d="0123456789abcdef";s.reserve(a.size()*2);for(auto v:a){s+=d[v>>4];s+=d[v&15];}return s;}
bool prove(const Key& key,std::string_view op,std::string_view box,uint64_t now,std::string_view receipt,std::string& output){
 output.clear();std::array<uint8_t,16> nonce{};esp_fill_random(nonce.data(),nonce.size());auto n=hx(nonce);
 std::string text="dd-paired-helper-v1\n"+std::string(op)+"\n"+std::string(box)+"\n"+std::to_string(now)+"\n"+n;
 if(!receipt.empty()){
  auto r=wisp::from_json(receipt,3);if(!r||r.value().type()!=wisp::Value::Type::Map||r.value().as_map().size()!=2)return false;
  auto* raw=r.value().find("raw");auto* tag=r.value().find("tag");if(!raw||!tag||raw->type()!=wisp::Value::Type::String||tag->type()!=wisp::Value::Type::String)return false;
  const std::string canonical=wisp::to_json(wisp::Value(wisp::List{*raw,*tag}));Key digest{};size_t len=0;
  if(psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(canonical.data()),canonical.size(),digest.data(),digest.size(),&len)!=PSA_SUCCESS||len!=digest.size())return false;
  text+='\n';text+=hx(digest);wipe(digest);
 }
 Key proof{};if(!psa_hmac(key,text,proof)){wipe(proof);return false;}
 output="{\"box\":\""+std::string(box)+"\",\"ts\":"+std::to_string(now)+",\"nonce\":\""+n+"\",\"proof\":\""+hx(proof)+"\""+(receipt.empty()?"":",\"receipt\":"+std::string(receipt))+"}";wipe(proof);return true;
}
}
EventPumpResult PairedEventPump::once(std::string_view origin,const Key& reader,std::string_view owner,std::string_view box,uint64_t now){
 Key key{};if(!psa_hmac(reader,"dotdock/paired-event-helper/v1",key))return EventPumpResult::Failed;
 struct Wipe{Key& k;~Wipe(){wipe(k);}} cleanup{key};
 std::array<uint8_t,16> boxbytes{};Key ownerbytes{};if(!synthetic_site_origin(origin)||!hex(box,boxbytes)||!hex(owner,ownerbytes))return EventPumpResult::Failed;
 const int64_t start=esp_timer_get_time();std::string q,raw;uint64_t elapsed=0;
 if(!prove(key,"pull",box,now,"",q)||!event_site_post(origin,"/device/event/pull",q,now,raw,elapsed))return EventPumpResult::Failed;
 auto doc=wisp::from_json(raw,6);if(!doc||doc.value().type()!=wisp::Value::Type::Map)return EventPumpResult::Failed;
 const auto& v=doc.value();auto* st=v.find("state");if(!st||st->type()!=wisp::Value::Type::String)return EventPumpResult::Failed;
 if(st->as_string()=="empty"&&v.as_map().size()==1)return EventPumpResult::Empty;
 auto* s=v.find("scope");auto* j=v.find("job");std::array<uint8_t,16> sc{};
 if(st->as_string()!="leased"||v.as_map().size()!=3||!s||s->type()!=wisp::Value::Type::String||!hex(s->as_string(),sc)||!j||(!scope_.empty()&&scope_!=s->as_string()))return EventPumpResult::Failed;
 const auto envelope=wisp::to_json(*j);std::string receipt;
 if(!sender_.send(envelope,key,owner,s->as_string(),box,now+elapsed,receipt))return EventPumpResult::Failed;
 scope_=s->as_string();
 auto delta=esp_timer_get_time()-start;if(delta<0||delta>20000000)return EventPumpResult::Failed;uint64_t current=now+uint64_t(delta/1000);
 if(!prove(key,"receipt",box,current,receipt,q)||!event_site_post(origin,"/device/event/receipt",q,current,raw,elapsed))return EventPumpResult::Failed;
 auto r=wisp::from_json(raw,2);if(!r||r.value().type()!=wisp::Value::Type::Map)return EventPumpResult::Failed;
 const auto* state=r.value().find("state");if(!state||state->type()!=wisp::Value::Type::String||(state->as_string()!="armed"&&state->as_string()!="delivered"))return EventPumpResult::Failed;
 return EventPumpResult::Sent;
}
}
