#include "durable-native-client.hpp"
#include "durable-native-vectors.hpp"
#include <openssl/evp.h>
#include <cassert>
#include <iostream>
using namespace ddprod;
struct MemoryStore final:ProtectedStore{Record b{};bool present=false,writeFail=false;
 bool available()const override{return true;} LoadResult load(Record& r)override{if(!present)return LoadResult::Missing;r=b;return LoadResult::Found;}
 bool replace(const Record&r)override{if(writeFail)return false;b=r;present=true;return true;} bool erase()override{wipe(b);present=false;return true;}};
int main(){
 constexpr uint64_t t=1798400000000ULL;const std::string origin="https://fixture-only.chatgpt.site",box=std::string(16*2,'0'); // build below
 Crypto crypto{
  .hmac=[](std::span<const uint8_t,32> k,std::string_view s,Key& out){size_t got=0;return EVP_Q_mac(nullptr,"HMAC",nullptr,"SHA256",nullptr,k.data(),k.size(),reinterpret_cast<const unsigned char*>(s.data()),s.size(),out.data(),out.size(),&got)!=nullptr&&got==out.size();},
  .random=[](Nonce& n){n.fill(7);return true;}, // deterministic host fixture only
  .digest=[](std::string_view s,Key& out){unsigned int n=0;return EVP_Digest(s.data(),s.size(),out.data(),&n,EVP_sha256(),nullptr)==1&&n==out.size();}
 };
 MemoryStore store;Link link;link.box.fill(1);link.owner.fill(2);link.reader.fill(4);link.status.fill(5);crypto.digest(origin,link.site);
 int reads=0,asks=0,replies=0,acks=0,mirrors=0;
 Transport tx=[&](std::string_view o,std::string_view path,std::string_view body,size_t limit){
   assert(o==origin);
   std::string expectedBox=tohex(link.box);Nonce nn{};nn.fill(7);auto n=tohex(nn);
   if(path=="/durable/device/mirror/poll"){
    ++mirrors;assert(limit==320);const auto owner=tohex(link.owner),ts=std::to_string(t+4+mirrors),ex=std::to_string(t+20000),id=std::string(32,'a');
    Key proof{};crypto.hmac(link.reader,"dotdock/durable/mirror/poll/v1\n"+origin+"\n"+owner+"\n"+expectedBox+"\n"+ts+"\n"+n,proof);assert(body.find(tohex(proof))!=std::string::npos);
    crypto.hmac(link.reader,"dotdock/durable/mirror/reply/v1\n"+origin+"\n"+owner+"\n"+expectedBox+"\n"+n+"\n"+id+"\n"+ex+"\n160\n389",proof);
    return Reply{200,"{\"state\":\"mirror\",\"id\":\""+id+"\",\"expires\":"+ex+",\"x\":160,\"y\":"+std::string(mirrors==1?"389":"390")+",\"proof\":\""+tohex(proof)+"\"}"};
   }
   if(path=="/durable/device/read"){++reads;assert(limit==14000);if(reads==1)assert(body=="{\"box\":\""+expectedBox+"\",\"ts\":"+std::to_string(t)+",\"nonce\":\""+n+"\",\"proof\":\""+proof_read+"\"}");
    if(reads==3){Key proof{};crypto.hmac(link.reader,"read-restore\n"+expectedBox+"\n"+std::to_string(t+100000001)+"\n"+n+"\n2",proof);assert(body.find(tohex(proof))!=std::string::npos&&body.find("\"restore_after\":2")!=std::string::npos);return Reply{200,"wire3"};}
    return Reply{200,reads==1?"wire1":"wire2"};}
   if(path=="/durable/device/voice/request"){++asks;assert(limit==160);assert(body=="{\"box\":\""+expectedBox+"\",\"ts\":"+std::to_string(t+1)+",\"nonce\":\""+n+"\",\"proof\":\""+proof_req+"\"}");
    std::string req;for(int i=0;i<16;i++)req+="08";return Reply{202,"{\"state\":\"requested\",\"request_id\":\""+req+"\",\"expires\":"+std::to_string(t+120000)+"}"};}
   if(path=="/durable/device/voice/reply"){++replies;assert(limit==14000);assert(body.find(proof_reply)!=std::string::npos);return Reply{200,"wire2"};}
   if(path=="/durable/device/voice/ack"){++acks;assert(limit==96);if(acks==1){assert(body.find("52727711fdc755c726756f9bbef8f4460765931ab759ae2dc0e2dc03302a4c4c")!=std::string::npos);return Reply{};}return Reply{200,"{\"acked\":true,\"seq\":2}"};}
   assert(false);return Reply{};
 };
 Decoder decode=[&](std::string_view wire,std::string_view b,const Key& key,uint64_t now,uint64_t last,std::string_view request,Decoded& out){
   assert(b==tohex(link.box)&&key==link.status);
   if(wire=="wire3"&&last==2&&request.empty()){out={3,now+1000,"restored work"};return true;}
   if(wire=="wire1"&&last<1&&request.empty()){out={1,now+1000,"synthetic view"};return true;}
   if(wire=="wire2"&&last<2&&!request.empty()){assert(hexid(request));out={2,now+1000,"synthetic voice view"};return true;}
   return false;
 };
 // Default generic headless build has no relay: never restore or issue a transport request.
 {DurableLink l(store);int called=0;Transport deny=[&](std::string_view,std::string_view,std::string_view,size_t){++called;return Reply{};};DurableDeviceClient unconfigured(l,crypto,deny,decode,"");std::string ignored;assert(!unconfigured.restore()&&!unconfigured.pollView(t,ignored)&&!unconfigured.requestVoice(t)&&called==0);}
 {DurableLink l(store);DurableDeviceClient c(l,crypto,tx,decode,origin);assert(c.siteBinding()==link.site);assert(l.activate(link,c.siteBinding()));std::string view;
  assert(c.pollView(t,view));assert(view=="synthetic view");assert(c.requestVoice(t+1));assert(!c.requestVoice(t+1));assert(!c.pollView(t+1,view));assert(c.fetchVoiceReply(t+2,view));assert(view=="synthetic voice view");assert(!c.fetchVoiceReply(t+3,view));assert(c.waitingForRenderAck()&&!c.ackRenderedVoice(t+3));assert(!c.requestVoice(t+3));assert(c.ackRenderedVoice(t+4));assert(!c.waitingForRenderAck());MirrorCommand m;assert(c.pollMirror(t+5,m)&&m.touch()&&m.x==160&&m.y==389);assert(!c.pollMirror(t+6,m));}
 {DurableLink l(store);DurableDeviceClient bad(l,crypto,tx,decode,"https://fixture-wrong.chatgpt.site");assert(!bad.restore());DurableDeviceClient c(l,crypto,tx,decode,origin);assert(c.restore());assert(l.linked()->last==2);std::string view;assert(!c.pollView(t+100000000,view));assert(view.empty());assert(c.pollView(t+100000001,view,true)&&view=="restored work");assert(l.linked()->last==3);}
 assert(reads==3&&asks==1&&replies==1&&acks==2);
 // Stage-specific regression uses actual HMAC and different proof per
 // time/nonce. It never consumes a view or a sequence.
 {MemoryStore separate;DurableLink l(separate);int nreply=0;
  std::string rid(32,'a'),nonceHex(32,'0');Nonce fixed{};fixed.fill(7);nonceHex=tohex(fixed);
  const auto ex=t+120000;
  Transport stages=[&](std::string_view o,std::string_view path,std::string_view body,size_t){
   assert(o==origin);
   if(path=="/durable/device/voice/request")return Reply{202,"{\"state\":\"requested\",\"request_id\":\""+rid+"\",\"expires\":"+std::to_string(ex)+"}"};
   assert(path=="/durable/device/voice/reply");++nreply;
   const auto ts=t+uint64_t(nreply);const auto stage=nreply==1?"queued":nreply==4?"bogus":nreply==6?"failed":"processing";
   const auto signedRequest="dotdock/durable/reply/read/v1\n"+origin+"\n"+tohex(link.owner)+"\n"+tohex(link.box)+"\n"+rid+"\n"+std::to_string(ex)+"\n"+std::to_string(ts)+"\n"+nonceHex;
   Key proof{};crypto.hmac(link.reader,signedRequest,proof);assert(body.find(tohex(proof))!=std::string::npos);
   const auto message="dotdock/durable/reply/stage/v1\n"+origin+"\n"+tohex(link.owner)+"\n"+tohex(link.box)+"\n"+rid+"\n"+std::to_string(ex)+"\n"+std::to_string(ts)+"\n"+nonceHex+"\n"+stage;
   crypto.hmac(link.reader,message,proof);if(nreply==2)proof[0]^=1;
   if(nreply==7)return Reply{200,"wire2"};
   return Reply{202,"{\"stage\":\""+std::string(stage)+"\",\"proof\":\""+tohex(proof)+"\"}",nreply==3?ex:ts};
  };
  DurableDeviceClient c(l,crypto,stages,decode,origin);assert(l.activate(link,c.siteBinding()));assert(c.requestVoice(t));std::string view;
  assert(c.voicePollStage()==VoicePollStage::Unknown);
  assert(!c.fetchVoiceReply(t+1,view)&&view.empty()&&c.voicePollStage()==VoicePollStage::Queued);
  for(unsigned n=2;n<=4;n++)assert(!c.fetchVoiceReply(t+n,view)&&view.empty()&&c.voicePollStage()==VoicePollStage::Queued);
  assert(!c.fetchVoiceReply(t+5,view)&&c.voicePollStage()==VoicePollStage::Processing);
  assert(!c.fetchVoiceReply(t+6,view)&&c.voicePollStage()==VoicePollStage::Failed);
  assert(l.linked()->last==link.last);
  assert(c.fetchVoiceReply(t+7,view)&&view=="synthetic voice view"&&c.waitingForRenderAck());
  c.resetSession();assert(c.voicePollStage()==VoicePollStage::Unknown);
 }
 // Prewake intent HMAC has a distinct domain and no synthetic event at boot.
 {MemoryStore separate;DurableLink l(separate);std::string rid(32,'b');int requests=0;
  Nonce n{};n.fill(7);const auto ex=t+120000;
  Transport intent=[&](std::string_view o,std::string_view path,std::string_view body,size_t limit){
   ++requests;assert(o==origin&&path=="/durable/device/voice/request-intent"&&limit==160);
   Key proof{};crypto.hmac(link.reader,"dotdock/durable/voice/intent/v1\n"+origin+"\n"+tohex(link.owner)+"\n"+tohex(link.box)+"\n"+std::to_string(t)+"\n"+tohex(n),proof);
   assert(body.find(tohex(proof))!=std::string::npos);
   return Reply{202,"{\"state\":\"requested\",\"request_id\":\""+rid+"\",\"expires\":"+std::to_string(ex)+"}"};
  };
  DurableDeviceClient c(l,crypto,intent,decode,origin);assert(l.activate(link,c.siteBinding()));
  assert(requests==0&&c.requestVoice(t,true)&&requests==1&&c.pendingRequest()==rid);
  assert(!c.requestVoice(t,true)&&requests==1);
  c.clearVoiceRequest();assert(c.pendingRequest().empty()&&requests==1);
 }
 // V2 only: exact signed distinct path; reject over-300s response and
 // overlapping requests without another wake. No real network.
 {MemoryStore separate;DurableLink l(separate);std::string rid(32,'c');int requests=0;
  Nonce n{};n.fill(7);uint64_t span=300001;
  Transport intent=[&](std::string_view o,std::string_view path,std::string_view body,size_t limit){
   ++requests;assert(o==origin&&path=="/durable/device/voice/request-intent-v2"&&limit==160);
   Key proof{};crypto.hmac(link.reader,"dotdock/durable/voice/intent/v2\n"+origin+"\n"+tohex(link.owner)+"\n"+tohex(link.box)+"\n"+std::to_string(t)+"\n"+tohex(n),proof);
   assert(body.find(tohex(proof))!=std::string::npos);
   return Reply{202,"{\"state\":\"requested\",\"request_id\":\""+rid+"\",\"expires\":"+std::to_string(t+span)+"}"};
  };
  DurableDeviceClient c(l,crypto,intent,decode,origin);assert(l.activate(link,c.siteBinding()));
  assert(!c.requestVoice(t,true,true)&&requests==1&&c.pendingRequest().empty());
  span=300000;assert(c.requestVoice(t,true,true)&&requests==2&&c.pendingExpiry()==t+300000);
  assert(c.voicePending(t+191000)&&!c.voicePending(t+300000));
  assert(!c.requestVoice(t+191000,true,true)&&requests==2);
  c.clearVoiceRequest();assert(c.pendingRequest().empty());
 }
 // View ACK first retains the exact one-use audio request until native
 // playback completes/skips; the old default ACK still clears it.
 {MemoryStore separate;DurableLink l(separate);std::string rid(32,'d');unsigned acks=0;const auto ex=t+300000;
  Transport tx=[&](std::string_view o,std::string_view path,std::string_view body,size_t){
   assert(o==origin);
   if(path=="/durable/device/voice/request-intent-v2")return Reply{202,"{\"state\":\"requested\",\"request_id\":\""+rid+"\",\"expires\":"+std::to_string(ex)+"}"};
   if(path=="/durable/device/voice/reply")return Reply{200,"wire2"};
   assert(path=="/durable/device/voice/ack");++acks;assert(body.find(rid)!=std::string::npos);
   return Reply{200,"{\"acked\":true,\"seq\":2}"};
  };
  DurableDeviceClient c(l,crypto,tx,decode,origin);assert(l.activate(link,c.siteBinding()));
  assert(c.requestVoice(t,true,true));std::string view;assert(c.fetchVoiceReply(t+1,view)&&c.waitingForRenderAck());
  assert(c.ackRenderedVoice(t+2,true)&&acks==1&&!c.waitingForRenderAck()&&c.pendingRequest()==rid&&c.pendingExpiry()==ex);
  assert(!c.requestVoice(t+3,true,true)&&c.voicePending(t+3));c.clearVoiceRequest();assert(!c.voicePending(t+4));
 }
 std::cout<<"PASS portable native transport client: actual HMAC-SHA256 matches independent server wire vectors; exact origin binding, user-triggered voice request, outstanding request isolation, durable sequence across simulated restart, rejection of replay. TLS/decoder/NVS/device hardware are injected test adapters.\n";
}
