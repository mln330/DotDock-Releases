#pragma once
#include "native-adapter.hpp"
namespace ddprod {
enum class EnrollmentStep { Idle, WaitingOwner, Compare, WaitingActivation, Active, Failed };
// Separate from legacy public commissioning. One-time compare only; active
// credentials are persisted and do not inherit the ECDH offer's expiration.
class Enrollment {
 DurableLink& link_;Crypto crypto_;Transport tx_;std::string origin_;Key site_{};
 ddmail::PairingEphemeral ephemeral_;ddmail::PairingOffer offer_;ddmail::PairingSecrets secrets_;
 EnrollmentStep step_=EnrollmentStep::Idle;uint64_t last_=0,next_=0;
 bool configured_=false;
 void erasePending(){ephemeral_.cancel();secrets_.clear();offer_={};last_=next_=0;}
 void fail(){erasePending();step_=EnrollmentStep::Failed;}
 bool timeOk(uint64_t now){if(now<1600000000000ULL||now<last_||!offer_.expires||now>=offer_.expires){fail();return false;}last_=now;return true;}
 bool responseTime(const Reply& r,uint64_t now){return !r.receivedAt||(r.receivedAt>=now&&r.receivedAt-now<=15000&&timeOk(r.receivedAt));}
 static bool parse(std::string_view raw,ddmail::PairingResponse& r){
  if(raw.empty()||raw.size()>1024||raw.find('\0')!=raw.npos)return false;
  auto doc=wisp::from_json(raw,2);if(!doc||doc.value().type()!=wisp::Value::Type::Map||doc.value().as_map().size()!=6)return false;
  auto& v=doc.value();auto* ver=v.find("version");auto* expiry=v.find("expires");uint64_t verN=0;
  if(!ver||!expiry||!ddmail::integer(*ver,verN)||verN!=1||!ddmail::integer(*expiry,r.expires))return false;
  for(auto key:{"pairId","devicePublicKey","serverPublicKey","ownerScope"}){const auto* p=v.find(key);if(!p||p->type()!=wisp::Value::Type::String)return false;}
  r.pairId=v.find("pairId")->as_string();r.devicePublicKey=v.find("devicePublicKey")->as_string();r.serverPublicKey=v.find("serverPublicKey")->as_string();r.ownerScope=v.find("ownerScope")->as_string();return true;
 }
 static bool activeResponse(std::string_view b){
  auto v=wisp::from_json(b,2);if(!v||v.value().type()!=wisp::Value::Type::Map||v.value().as_map().size()!=2)return false;
  auto* phase=v.value().find("phase");auto* durable=v.value().find("durable");
  return phase&&phase->type()==wisp::Value::Type::String&&phase->as_string()=="active"&&durable&&durable->type()==wisp::Value::Type::Bool&&durable->as_bool();
 }
 public:
 Enrollment(DurableLink& link,Crypto crypto,Transport tx,std::string_view origin):link_(link),crypto_(std::move(crypto)),tx_(std::move(tx)),origin_(origin){configured_=siteOrigin(origin_)&&crypto_.digest&&crypto_.digest(origin_,site_)&&nonzero(site_);}
 EnrollmentStep step()const{return step_;}
 bool restore(){erasePending();if(!configured_||!link_.restore(site_)){step_=EnrollmentStep::Idle;return false;}step_=EnrollmentStep::Active;return true;}
 bool begin(uint64_t now){
  if(step_==EnrollmentStep::Active||link_.active())return false;
  erasePending();if(!configured_||!link_.canEnroll()||!ephemeral_.begin(now,offer_)){fail();return false;}
  step_=EnrollmentStep::WaitingOwner;last_=next_=now;return true;
 }
 std::string publicOffer()const{if(step_!=EnrollmentStep::WaitingOwner)return {};return "{\"version\":1,\"pairId\":\""+offer_.pairId+"\",\"devicePublicKey\":\""+offer_.devicePublicKey+"\",\"expires\":"+std::to_string(offer_.expires)+"}";}
 std::string_view comparisonCode()const{return step_==EnrollmentStep::Compare?std::string_view(secrets_.code):std::string_view{};}
 bool confirmCompared(std::string_view code,uint64_t now){
  if(step_!=EnrollmentStep::Compare||!timeOk(now))return false;
  std::string proof;if(!ddmail::pairingDeviceProof(secrets_,code,proof)){fail();return false;}
  step_=EnrollmentStep::WaitingActivation;next_=now+2000;
  // Send proof once. An ambiguous response must not cause re-confirmation.
  const auto result=tx_(origin_,"/durable/device/pair/confirm","{\"pair_id\":\""+offer_.pairId+"\",\"proof\":\""+proof+"\"}",128);
  return responseTime(result,now);
 }
 EnrollmentStep poll(uint64_t now){
  if(step_==EnrollmentStep::Active||step_==EnrollmentStep::Idle||step_==EnrollmentStep::Failed)return step_;
  if(!timeOk(now)||step_==EnrollmentStep::Compare||now<next_)return step_;
  next_=now+2000;
  if(step_==EnrollmentStep::WaitingOwner){
   auto r=tx_(origin_,"/durable/device/pair/response","{\"pair_id\":\""+offer_.pairId+"\"}",1024);
   if(!responseTime(r,now)||r.status!=200)return step_;
   ddmail::PairingResponse decoded;if(!parse(r.body,decoded)||!ephemeral_.accept(decoded,last_,secrets_)){fail();return step_;}
   step_=EnrollmentStep::Compare;return step_;
  }
  Nonce n{};std::string proof;if(!crypto_.random||!crypto_.random(n)||!nonzero(n)||!ddmail::pairingPhaseProof(secrets_,now,tohex(n),proof)){fail();return step_;}
  auto r=tx_(origin_,"/durable/device/pair/state","{\"pair_id\":\""+offer_.pairId+"\",\"ts\":"+std::to_string(now)+",\"nonce\":\""+tohex(n)+"\",\"proof\":\""+proof+"\"}",128);
  if(!responseTime(r,now)||r.status!=200||!activeResponse(r.body))return step_;
  if(!activateConfirmed(link_,secrets_,site_)){fail();return step_;}
  erasePending();step_=EnrollmentStep::Active;return step_;
 }
 void cancelPending(){if(step_!=EnrollmentStep::Active){erasePending();step_=EnrollmentStep::Idle;}}
};
}
