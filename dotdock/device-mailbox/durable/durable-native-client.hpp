#pragma once
#include "durable-device.hpp"
#include <functional>
#include <string>
#include <charconv>
namespace ddprod {
using Nonce=std::array<uint8_t,16>;
struct Crypto {
 std::function<bool(std::span<const uint8_t,32>,std::string_view,Key&)> hmac;
 std::function<bool(Nonce&)> random;
 std::function<bool(std::string_view,Key&)> digest;
};
// Adapter supplies TLS trust, host validation/no redirects, bounded responses;
// URL is passed separately as approved, pinned site origin.
struct Reply {int status=0;std::string body;uint64_t receivedAt=0;};
using Transport=std::function<Reply(std::string_view,std::string_view,std::string_view,size_t)>;
struct Decoded {uint64_t seq=0,expires=0;std::string view;uint64_t issued=0;};
using Decoder=std::function<bool(std::string_view,std::string_view,const Key&,uint64_t,uint64_t,std::string_view,Decoded&)>;
inline std::string tohex(std::span<const uint8_t> a){std::string out;out.reserve(a.size()*2);constexpr char h[]="0123456789abcdef";for(auto b:a){out+=h[b>>4];out+=h[b&15];}return out;}
inline bool hexid(std::string_view s){return s.size()==32&&std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
inline bool siteOrigin(std::string_view s){
 const std::string_view p="https://",suf=".chatgpt.site";if(!s.starts_with(p)||!s.ends_with(suf)||s.size()>160)return false;
 auto host=s.substr(p.size());if(host.size()<=suf.size()||host.front()=='.'||host.front()=='-'||host.find("..")!=host.npos||host.find(".-")!=host.npos||host.find("-.")!=host.npos)return false;
 if(!std::all_of(host.begin(),host.end(),[](char c){return(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='-';}))return false;
 size_t start=0;while(start<host.size()){const auto end=host.find('.',start);const auto label=host.substr(start,end==host.npos?host.size()-start:end-start);if(label.empty()||label.size()>63||label.front()=='-'||label.back()=='-')return false;if(end==host.npos)break;start=end+1;}return true;
}
inline bool parseRequest(std::string_view s,std::string& id,uint64_t& expires){
 // Exact compact JSON emitted by durable-router. Reject everything else.
 constexpr std::string_view p="{\"state\":\"requested\",\"request_id\":\"",mid="\",\"expires\":";
 if(!s.starts_with(p)||!s.ends_with("}")||s.size()>160)return false;
 s.remove_prefix(p.size());if(s.size()<32+mid.size()+1)return false;
 auto x=s.substr(0,32);if(!hexid(x))return false;s.remove_prefix(32);if(!s.starts_with(mid))return false;s.remove_prefix(mid.size());s.remove_suffix(1);
 uint64_t n=0;auto [at,e]=std::from_chars(s.data(),s.data()+s.size(),n);if(e!=std::errc{}||at!=s.data()+s.size())return false;
 id=x;expires=n;return true;
}
struct MirrorCommand {uint64_t expires=0;int x=-1,y=-1;bool touch()const{return x>=0&&y>=0;} };
enum class VoicePollStage { Unknown, Queued, Processing, Failed };
enum class IdleReadStatus;struct IdleSnapshot;
using IdleDecipher=bool(*)(std::span<const uint8_t,32>,std::span<const uint8_t,12>,std::string_view,std::span<const uint8_t>,std::span<const uint8_t,16>,std::span<uint8_t>,size_t&);
using IdleValidate=std::function<bool(std::string_view,uint64_t,uint64_t,uint64_t)>;
class DurableDeviceClient {
 DurableLink& link_;Crypto crypto_;Transport transport_;Decoder decode_;
 std::string origin_;Key site_{};bool configured_=false,lastStatusDenied_=false;uint64_t clockFloor_=0;std::string request_;uint64_t requestExpires_=0,awaitingAck_=0,lastIssued_=0,lastExpires_=0;VoicePollStage voiceStage_=VoicePollStage::Unknown;
 const Link* check(uint64_t now){
  if(!configured_||now<1600000000000ULL||now>9007199254600000ULL||now<clockFloor_)return nullptr;
  const auto* l=link_.linked();if(!l||l->site!=site_)return nullptr;clockFloor_=now;return l;
 }
 bool signedProof(const Link& l,std::string_view msg,std::string& result){
  Key k{};if(!crypto_.hmac||!crypto_.hmac(l.reader,msg,k)){wipe(k);return false;}
  result=tohex(k);wipe(k);return true;
 }
 bool getNonce(Nonce& n){return crypto_.random&&crypto_.random(n)&&nonzero(n);}
 bool openAndCommit(const Link& l,const Reply& r,uint64_t now,std::string& view,bool voice,const std::function<bool(std::string_view)>& checkIdle={}){
  view.clear();if(r.receivedAt&&(r.receivedAt<now||r.receivedAt-now>15000))return false;
  if(r.receivedAt)now=r.receivedAt;
  if(voice&&now>=requestExpires_)return false;
  if(r.status!=200||r.body.empty()||r.body.size()>14000||!decode_)return false;
  Decoded result{};if(!decode_(r.body,tohex(l.box),l.status,now,l.last,voice?std::string_view(request_):std::string_view{},result)||result.expires<=now||result.view.empty()||result.view.size()>6800)return false;
  // Decoder has already validated native schema and exact voice request ID.
  if(voice&&(request_.empty()||result.expires>requestExpires_))return false;
  if(!voice&&checkIdle&&!checkIdle(result.view)){for(volatile char& c:result.view)c=0;return false;}
  if(!link_.commitSequence(result.seq)){for(volatile char& c:result.view)c=0;return false;}
  lastIssued_=result.issued;lastExpires_=result.expires;view=std::move(result.view);return true;
 }
 public:
 DurableDeviceClient(DurableLink& link,Crypto crypto,Transport transport,Decoder decoder,std::string_view origin):
 link_(link),crypto_(std::move(crypto)),transport_(std::move(transport)),decode_(std::move(decoder)),origin_(origin){
  configured_=siteOrigin(origin_)&&crypto_.digest&&crypto_.digest(origin_,site_)&&nonzero(site_);
 }
 IdleReadStatus pollIdle(uint64_t,IdleDecipher,const IdleValidate&,IdleSnapshot&);
 const Key& siteBinding() const{return site_;}
 bool restore(){return configured_&&link_.restore(site_);}
 bool takeStatusDenied(){const bool v=lastStatusDenied_;lastStatusDenied_=false;return v;}
 // This proof is intentionally idempotent and restricted to revoking the
 // immutable old box. It cannot authorize a read/voice/new owner. The
 // server retains only a hash of it and the distinct signed receipt.
 void resetSession(){request_.clear();requestExpires_=0;awaitingAck_=0;lastIssued_=lastExpires_=0;lastStatusDenied_=false;clockFloor_=0;voiceStage_=VoicePollStage::Unknown;}
 bool unlink(){
  const auto* l=link_.unlinkRecord();
  if(!configured_||!l||l->site!=site_)return false;
  const auto box=tohex(l->box),owner=tohex(l->owner),binding=origin_+"\n"+owner+"\n"+box;
  std::string proof,receipt;
  if(!signedProof(*l,"dotdock/durable/unlink/request/v1\n"+binding,proof)||!signedProof(*l,"dotdock/durable/unlink/receipt/v1\n"+binding,receipt))return false;
  const auto body="{\"box\":\""+box+"\",\"proof\":\""+proof+"\"}";
  const auto r=transport_(origin_,"/durable/device/unlink",body,160);
  for(volatile char& c:proof)c=0;
  const auto expected="{\"unlinked\":true,\"receipt\":\""+receipt+"\"}";
  for(volatile char& c:receipt)c=0;
  if(r.status!=200||r.body.size()!=expected.size())return false;
  unsigned diff=0;for(size_t i=0;i<expected.size();i++)diff|=unsigned(expected[i]^r.body[i]);
  if(diff||!link_.finishUnlink())return false;
  resetSession();return true;
 }
 bool pollView(uint64_t now,std::string& view,bool restoreWork=false,bool dashboardRoute=false,const std::function<bool(std::string_view)>& checkIdle={}){
  lastStatusDenied_=false;view.clear();const auto* l=check(now);if(!l||(!request_.empty()&&now<requestExpires_))return false;Nonce n{};if(!getNonce(n))return false;
  const auto box=tohex(l->box),ns=tohex(n),ts=std::to_string(now);
  // A cold boot has a durable replay floor but no in-RAM report. Ask
  // the authenticated gateway for a new sequence, without extending expiry.
  const auto floor=std::to_string(l->last);
  const std::string domain=dashboardRoute?(restoreWork?"read-dashboard-restore":"read-dashboard"):(restoreWork?"read-restore":"read");
  const auto message=domain+"\n"+box+"\n"+ts+"\n"+ns+(restoreWork?"\n"+floor:"");
  std::string proof;if(!signedProof(*l,message,proof))return false;
  const auto body="{\"box\":\""+box+"\",\"ts\":"+ts+",\"nonce\":\""+ns+"\",\"proof\":\""+proof+"\""+(restoreWork?",\"restore_after\":"+floor:"")+"}";
  auto r=transport_(origin_,dashboardRoute?"/durable/device/dashboard/read":"/durable/device/read",body,14000);
  lastStatusDenied_=(r.status==403||(dashboardRoute&&r.status==404))&&r.receivedAt>=now&&r.receivedAt-now<=15000;
  return openAndCommit(*l,r,now,view,false,checkIdle);
 }
 bool pollMirror(uint64_t now,MirrorCommand& out){
  out={};const auto* l=check(now);if(!l)return false;
  Nonce n{};if(!getNonce(n))return false;
  const auto box=tohex(l->box),owner=tohex(l->owner),ns=tohex(n),ts=std::to_string(now);
  std::string proof;if(!signedProof(*l,"dotdock/durable/mirror/poll/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+ts+"\n"+ns,proof))return false;
  const auto body="{\"box\":\""+box+"\",\"ts\":"+ts+",\"nonce\":\""+ns+"\",\"proof\":\""+proof+"\"}";
  auto r=transport_(origin_,"/durable/device/mirror/poll",body,320);
  if(r.receivedAt&&(r.receivedAt<now||r.receivedAt-now>15000))return false;
  if(r.receivedAt)now=r.receivedAt;
  if(r.status!=200||r.body.size()>320)return false;
  constexpr std::string_view prefix="{\"state\":\"mirror\",\"id\":\"",exmark="\",\"expires\":",xmark=",\"x\":",ymark=",\"y\":",pmark=",\"proof\":\"",tail="\"}";
  std::string_view b=r.body;if(!b.starts_with(prefix)||!b.ends_with(tail))return false;b.remove_prefix(prefix.size());b.remove_suffix(tail.size());if(b.size()<32)return false;
  const auto id=b.substr(0,32);if(!hexid(id))return false;b.remove_prefix(32);if(!b.starts_with(exmark))return false;b.remove_prefix(exmark.size());
  auto take=[&](std::string_view mark,std::string_view& v){const auto p=b.find(mark);if(p==b.npos)return false;v=b.substr(0,p);b.remove_prefix(p+mark.size());return true;};
  std::string_view exs,xs,ys;if(!take(xmark,exs)||!take(ymark,xs)||!take(pmark,ys)||b.size()!=64)return false;
  uint64_t ex=0;int x=-2,y=-2;auto [ep,ee]=std::from_chars(exs.data(),exs.data()+exs.size(),ex);auto [xp,xe]=std::from_chars(xs.data(),xs.data()+xs.size(),x);auto [yp,ye]=std::from_chars(ys.data(),ys.data()+ys.size(),y);
  if(ee!=std::errc{}||ep!=exs.data()+exs.size()||xe!=std::errc{}||xp!=xs.data()+xs.size()||ye!=std::errc{}||yp!=ys.data()+ys.size()||ex<=now||ex-now>30000)return false;
  const bool idle=x==-1&&y==-1&&id==std::string(32,'0');const bool tap=x>=0&&x<320&&y>=0&&y<480&&id!=std::string(32,'0');if(!idle&&!tap)return false;
  std::string expected;if(!signedProof(*l,"dotdock/durable/mirror/reply/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+ns+"\n"+std::string(id)+"\n"+std::string(exs)+"\n"+std::string(xs)+"\n"+std::string(ys),expected))return false;
  unsigned diff=0;for(size_t i=0;i<64;i++)diff|=unsigned(b[i]^expected[i]);if(diff)return false;out={ex,x,y};return true;
 }
 // Owner-authenticated HTTPS control requests a single device-originated
 // voice start. The response must be nonce-bound and HMAC authenticated.
 bool pollTalkGesture(uint64_t now){
  const auto* l=check(now);if(!l||voicePending(now))return false;
  Nonce n{};if(!getNonce(n))return false;
  const auto box=tohex(l->box),owner=tohex(l->owner),ns=tohex(n),ts=std::to_string(now);
  std::string proof;if(!signedProof(*l,"dotdock/durable/gesture/poll/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+ts+"\n"+ns,proof))return false;
  const auto body="{\"box\":\""+box+"\",\"ts\":"+ts+",\"nonce\":\""+ns+"\",\"proof\":\""+proof+"\"}";
  auto r=transport_(origin_,"/durable/device/gesture/poll",body,256);
  if(r.receivedAt&&(r.receivedAt<now||r.receivedAt-now>15000))return false;
  if(r.receivedAt)now=r.receivedAt;
  if(r.status!=200)return false;
  constexpr std::string_view start="{\"state\":\"talk\",\"id\":\"",mid="\",\"expires\":",end=",\"proof\":\"",tail="\"}";
  std::string_view b=r.body;if(!b.starts_with(start)||!b.ends_with(tail)||b.size()>256)return false;b.remove_prefix(start.size());b.remove_suffix(tail.size());if(b.size()<32)return false;
  const auto id=b.substr(0,32);if(!hexid(id))return false;b.remove_prefix(32);if(!b.starts_with(mid))return false;b.remove_prefix(mid.size());const auto pos=b.find(end);if(pos==b.npos)return false;
  const auto expiry=b.substr(0,pos);uint64_t ex=0;const auto [ptr,err]=std::from_chars(expiry.data(),expiry.data()+expiry.size(),ex);if(err!=std::errc{}||ptr!=expiry.data()+expiry.size()||ex<=now||ex-now>20000)return false;b.remove_prefix(pos+end.size());if(b.size()!=64)return false;
  std::string expected;if(!signedProof(*l,"dotdock/durable/gesture/reply/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+ns+"\n"+std::string(id)+"\n"+std::string(expiry),expected))return false;
  unsigned diff=0;for(size_t i=0;i<64;i++)diff|=unsigned(b[i]^expected[i]);return diff==0;
 }
 // Invoke only after an intentional physical talk gesture. Not at boot and
 // not on idle polling. The phone subsequently grants and captures raw audio.
 bool requestVoice(uint64_t now,bool prewake=false,bool longIntent=false){
  if(longIntent&&!prewake)return false;
  const auto* l=check(now);if(!l)return false;if(!request_.empty()&&now<requestExpires_)return false;
  request_.clear();requestExpires_=0;awaitingAck_=0;voiceStage_=VoicePollStage::Unknown;Nonce n{};if(!getNonce(n))return false;
  const auto box=tohex(l->box),owner=tohex(l->owner),ns=tohex(n),ts=std::to_string(now);
  std::string proof;if(!signedProof(*l,(longIntent?"dotdock/durable/voice/intent/v2\n":prewake?"dotdock/durable/voice/intent/v1\n":"dotdock/durable/voice/request/v1\n")+origin_+"\n"+owner+"\n"+box+"\n"+ts+"\n"+ns,proof))return false;
  const auto body="{\"box\":\""+box+"\",\"ts\":"+ts+",\"nonce\":\""+ns+"\",\"proof\":\""+proof+"\"}";
  auto r=transport_(origin_,longIntent?"/durable/device/voice/request-intent-v2":prewake?"/durable/device/voice/request-intent":"/durable/device/voice/request",body,160);if(r.receivedAt&&(r.receivedAt<now||r.receivedAt-now>15000))return false;
  if(r.receivedAt)now=r.receivedAt;
  if(r.status!=202)return false;
  std::string req;uint64_t expiry=0;if(!parseRequest(r.body,req,expiry)||expiry<=now||expiry-now>(longIntent?300000:150000))return false;
  request_=std::move(req);requestExpires_=expiry;return true;
 }
 bool fetchVoiceReply(uint64_t now,std::string& view){
  view.clear();const auto* l=check(now);if(!l||request_.empty()||now>=requestExpires_||awaitingAck_)return false;
  Nonce n{};if(!getNonce(n))return false;
  const auto box=tohex(l->box),owner=tohex(l->owner),ns=tohex(n),ts=std::to_string(now);
  std::string proof;auto message="dotdock/durable/reply/read/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+request_+"\n"+std::to_string(requestExpires_)+"\n"+ts+"\n"+ns;
  if(!signedProof(*l,message,proof))return false;
  const auto body="{\"box\":\""+box+"\",\"request_id\":\""+request_+"\",\"ts\":"+ts+",\"nonce\":\""+ns+"\",\"proof\":\""+proof+"\"}";
  auto r=transport_(origin_,"/durable/device/voice/reply",body,14000);
  // Stage receipts are optional and never render a view or change sequence.
  // Exact canonical body, same request, expiry and fresh nonce authenticated.
  if(r.status==202){
   const auto arrived=r.receivedAt?r.receivedAt:now;
   if(arrived<now||arrived-now>15000||arrived>=requestExpires_)return false;
   constexpr std::string_view prefix="{\"stage\":\"",mid="\",\"proof\":\"",tail="\"}";
   std::string_view b=r.body;if(b.size()>112||!b.starts_with(prefix)||!b.ends_with(tail))return false;
   b.remove_prefix(prefix.size());b.remove_suffix(tail.size());auto split=b.find(mid);if(split==b.npos)return false;
   const auto stage=b.substr(0,split);b.remove_prefix(split+mid.size());if(b.size()!=64)return false;
   auto next=stage=="queued"?VoicePollStage::Queued:stage=="processing"?VoicePollStage::Processing:stage=="failed"?VoicePollStage::Failed:VoicePollStage::Unknown;
   if(next==VoicePollStage::Unknown)return false;
   std::string expected;if(!signedProof(*l,"dotdock/durable/reply/stage/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+request_+"\n"+std::to_string(requestExpires_)+"\n"+ts+"\n"+ns+"\n"+std::string(stage),expected))return false;
   unsigned diff=0;for(size_t i=0;i<64;i++)diff|=unsigned(b[i]^expected[i]);if(diff)return false;
   voiceStage_=next;return false;
  }
  // Decoder is required to bind native view_id to the passed exact request.
  const bool ok=openAndCommit(*l,r,now,view,true);if(ok){const auto* saved=link_.linked();if(!saved)return false;awaitingAck_=saved->last;}return ok;
 }
 // Only invoke after the private display sink reports successful native render.
 bool ackRenderedVoice(uint64_t now,bool keepRequest=false){
  const auto* l=check(now);if(!l||!awaitingAck_||request_.empty()||now>=requestExpires_)return false;
  Nonce n{};if(!getNonce(n))return false;const auto box=tohex(l->box),owner=tohex(l->owner),ns=tohex(n),ts=std::to_string(now),seq=std::to_string(awaitingAck_);
  const auto msg="dotdock/durable/reply/ack/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+request_+"\n"+std::to_string(requestExpires_)+"\n"+seq+"\n"+ts+"\n"+ns;
  std::string proof;if(!signedProof(*l,msg,proof))return false;
  const auto body="{\"box\":\""+box+"\",\"request_id\":\""+request_+"\",\"seq\":"+seq+",\"ts\":"+ts+",\"nonce\":\""+ns+"\",\"proof\":\""+proof+"\"}";
  const auto r=transport_(origin_,"/durable/device/voice/ack",body,96);
  if(r.receivedAt&&(r.receivedAt<now||r.receivedAt>=requestExpires_||r.receivedAt-now>15000))return false;
  if(r.status!=200||r.body!="{\"acked\":true,\"seq\":"+seq+"}")return false;
  if(!keepRequest){request_.clear();requestExpires_=0;}awaitingAck_=0;voiceStage_=VoicePollStage::Unknown;return true;
 }
 uint64_t viewIssued()const{return lastIssued_;}
 uint64_t viewExpires()const{return lastExpires_;}
 VoicePollStage voicePollStage()const{return voiceStage_;}
 bool waitingForRenderAck()const{return awaitingAck_!=0;}
 void clearVoiceRequest(){request_.clear();requestExpires_=0;awaitingAck_=0;voiceStage_=VoicePollStage::Unknown;}
 bool voicePending(uint64_t now)const{return !request_.empty()&&now<requestExpires_;}
 std::string_view pendingRequest()const{return request_;}
 uint64_t pendingExpiry()const{return requestExpires_;}
};
}
