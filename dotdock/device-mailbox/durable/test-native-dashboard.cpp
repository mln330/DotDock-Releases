// Tests the exact firmware decoder with real AES-GCM and synthetic data only.
#define main legacy_fixture_main
#include "../native-pairing-client-fixture.cpp"
#undef main
#include "native-adapter.hpp"
#include <openssl/rand.h>
using namespace ddprod;
static std::string encrypted(std::string_view plain,uint64_t exp,uint64_t seq=5){
 Key k{};k.fill(0xcd);std::array<uint8_t,12> iv{};assert(RAND_bytes(iv.data(),iv.size())==1);
 std::array<uint8_t,16> tag{};const std::string aad="[1,\""+id+"\","+std::to_string(seq)+","+std::to_string(base)+","+std::to_string(exp)+"]";
 std::vector<uint8_t> out(plain.size()+16);auto* c=EVP_CIPHER_CTX_new();int n=0,total=0;
 assert(c&&EVP_EncryptInit_ex(c,EVP_aes_256_gcm(),nullptr,k.data(),iv.data())==1);
 assert(EVP_EncryptUpdate(c,nullptr,&n,(const unsigned char*)aad.data(),aad.size())==1);
 assert(EVP_EncryptUpdate(c,out.data(),&n,(const unsigned char*)plain.data(),plain.size())==1);total=n;
 assert(EVP_EncryptFinal_ex(c,out.data()+total,&n)==1);total+=n;
 assert(EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,16,tag.data())==1);EVP_CIPHER_CTX_free(c);out.resize(total);
 return aad.substr(0,aad.size()-1)+",\""+fh(iv)+"\",\""+fh(out)+"\",\""+fh(tag)+"\"]";
}
static bool scene(std::string_view raw){const auto p=wisp::from_json(raw,12);return p&&p.value().find("nodes");}
struct ScopeMemoryStore final:ProtectedStore{
 Record b{};bool present=false;
 bool available()const override{return true;} LoadResult load(Record& r)override{if(!present)return LoadResult::Missing;r=b;return LoadResult::Found;}
 bool replace(const Record&r)override{b=r;present=true;return true;} bool erase()override{ddprod::wipe(b);present=false;return true;}
};
int main(){
 const auto dashboard=nativeDecoder(ddmail::psa_decipher,scene,IdleViewScope::ProtectedDashboard);
 const auto workOnly=nativeDecoder(ddmail::psa_decipher,scene,IdleViewScope::ProtectedWorkOnly);
 const auto disabled=nativeDecoder(ddmail::psa_decipher,scene,IdleViewScope::Disabled);
 const std::string good=R"({"version":1,"work":[{"title":"DotDock synthetic fixture","detail":"No actual user records","blocked":false}],"reports":[],"reminders":[{"title":"Synthetic reminder","when":"2026-12-30 08:00 PT","urgency":1}],"actions":[{"title":"Synthetic action","detail":"Due 2026-12-31","due":false}],"usage":{"label":"Work/Codex weekly","percent":42,"reset_seconds":604800}})";
 const std::string work=R"({"version":1,"work":[{"title":"DotDock synthetic fixture","detail":"No actual user records","blocked":false}],"reports":[],"reminders":null,"actions":null,"usage":null})";
 assert(validateDashboardStatus(good));assert(validateDashboardStatus(work));assert(!validateWorkOnlyStatus(good));assert(validateWorkOnlyStatus(work));
 auto reject=[&](std::string_view old,std::string_view value){auto a=good;auto i=a.find(old);assert(i!=std::string::npos);a.replace(i,old.size(),value);assert(!validateDashboardStatus(a));};
 reject("2026-12-30 08:00 PT","Synthetic reminder notes");reject("2026-12-30 08:00 PT","2026-99-30 08:00 PT");reject("Due 2026-12-31","Synthetic private notes");reject("Work/Codex weekly","Dot quota");reject("604800","604801");reject("42","101");reject("DotDock synthetic fixture",std::string(65,'x'));reject("\"urgency\":1","\"urgency\":1,\"notes\":\"extra\"");
 Key k{};k.fill(0xcd);Decoded d;
 const auto wire=encrypted(good,base+7200000),w=encrypted(work,base+7200000);
 assert(dashboard(wire,id,k,base,4,"",d)&&d.view==good);
 assert(dashboard(w,id,k,base,4,"",d)&&d.view==work);
 assert(!workOnly(wire,id,k,base,4,"",d)&&d.view.empty());
 assert(!disabled(wire,id,k,base,4,"",d)&&d.view.empty());
 assert(!dashboard(wire,id,k,base,5,"",d));assert(!dashboard(wire,id,k,base+7200000,4,"",d));
 assert(!dashboard(wire,id,k,base,4,std::string(32,'b'),d));
 const auto tampered=wire.substr(0,wire.size()-2)+(wire[wire.size()-2]=='0'?"1]":"0]");
 assert(!dashboard(tampered,id,k,base,4,"",d));
 // Verify the exact transport/HMAC domain, no sequence commit from expanded
 // payload on the work-only route even in the opted-in decoder.
 ScopeMemoryStore store;Link confirmed;assert(ddmail::hex(id,confirmed.box));confirmed.owner.fill(2);confirmed.reader.fill(4);confirmed.status=k;
 const std::string site="https://fixture-only.chatgpt.site";
 Crypto crypto{.hmac=ddmail::psa_hmac,.random=[](Nonce& n){n.fill(7);return true;},.digest=[](std::string_view s,Key& out){unsigned int n=0;return EVP_Digest(s.data(),s.size(),out.data(),&n,EVP_sha256(),nullptr)==1&&n==32;}};
 assert(crypto.digest(site,confirmed.site));
 bool deny=false,routeWork=false,restore=false;uint64_t t=base,seq=5;int reads=0;std::string expectedView=good;
 Transport transport=[&](std::string_view o,std::string_view route,std::string_view body,size_t cap){
   ++reads;assert(o==site&&cap==14000&&route==(routeWork?"/durable/device/read":"/durable/device/dashboard/read"));
   const std::string domain=routeWork?(restore?"read-restore":"read"):(restore?"read-dashboard-restore":"read-dashboard");
   const std::string ts=std::to_string(t),nonce="07070707070707070707070707070707";
   auto parsed=wisp::from_json(body,3);assert(parsed);
   const auto* floor=parsed.value().find("restore_after");assert(bool(floor)==restore);
   std::string msg=domain+"\n"+id+"\n"+ts+"\n"+nonce;if(floor)msg+="\n"+std::to_string(floor->as_int());
   Key proof{};assert(ddmail::psa_hmac(confirmed.reader,msg,proof));assert(parsed.value().find("proof")->as_string()==ddprod::tohex(proof));
   if(deny)return Reply{403,"",t+1};
   return Reply{200,encrypted(expectedView,base+7200000,seq),t+1};
 };
 {DurableLink l(store);DurableDeviceClient c(l,crypto, transport,dashboard,site);assert(l.activate(confirmed,c.siteBinding()));
  std::string view;routeWork=true;
  assert(!c.pollView(t,view,false,false,validateWorkOnlyStatus));assert(l.linked()->last==0&&view.empty());
  routeWork=false;++t;assert(c.pollView(t,view,false,true,validateDashboardStatus)&&view==good&&l.linked()->last==5);
  ++t;assert(!c.pollView(t,view,false,true,validateDashboardStatus)&&view.empty());
 }
 {DurableLink l(store);DurableDeviceClient c(l,crypto,transport,dashboard,site);assert(c.restore()&&l.linked()->last==5);std::string view;
  ++t;restore=true;seq=6;assert(c.pollView(t,view,true,true,validateDashboardStatus)&&view==good&&l.linked()->last==6);
  deny=true;++t;assert(!c.pollView(t,view,true,true,validateDashboardStatus)&&c.takeStatusDenied()&&view.empty());
  deny=false;routeWork=true;expectedView=work;seq=7;++t;assert(c.pollView(t,view,true,false,validateWorkOnlyStatus)&&view==work&&l.linked()->last==7);
 }
 assert(reads==6);
 std::cout<<"PASS native dashboard opt-in: AES-GCM decode, exact scope/usage/date bounds, cross-route rejection before durable sequence, reboot restore, denial & work fallback; synthetic fixture only\n";
}
