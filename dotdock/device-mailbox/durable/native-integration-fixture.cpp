// Reuse known legacy host cryptographic adapters; no device, Site or account.
#define main legacy_fixture_main
#include "../native-pairing-client-fixture.cpp"
#undef main
#include "native-enrollment.hpp"
#ifdef DD_REAL_SCENE_VALIDATOR
#include "wisp/shell/dotdock_scene.hpp"
#endif
using namespace ddprod;
struct Store final:ProtectedStore {Record bytes{};bool present=false,protected_=true,failWrite=false;bool available()const override{return protected_;}
 LoadResult load(Record& r)override{if(!protected_)return LoadResult::Error;if(!present)return LoadResult::Missing;r=bytes;return LoadResult::Found;}
 bool replace(const Record& r)override{if(failWrite||!protected_)return false;bytes=r;present=true;return true;}
 bool erase()override{ddprod::wipe(bytes);present=false;return true;}};
static bool sceneFixture(std::string_view view){
#ifdef DD_REAL_SCENE_VALIDATOR
 return bool(wisp::shell::dotdock::validate_scene(view));
#else
 auto v=wisp::from_json(view,12);return v&&v.value().type()==wisp::Value::Type::Map&&v.value().find("nodes")&&v.value().find("title");
#endif
}
int main(){
 Store storage;unsigned confirmations=0;bool ready=false,active=false;
 Crypto crypto{.hmac=ddmail::psa_hmac,.random=[](Nonce& n){n.fill(7);return true;},.digest=[](std::string_view s,ddprod::Key& out){unsigned int n=0;return EVP_Digest(s.data(),s.size(),out.data(),&n,EVP_sha256(),nullptr)==1&&n==out.size();}};
 Transport tx=[&](std::string_view o,std::string_view p,std::string_view b,size_t){
  assert(o==origin);auto v=wisp::from_json(b,3);assert(v&&v.value().find("pair_id")&&v.value().find("pair_id")->as_string()==id);
  if(p=="/durable/device/pair/response")return ready?Reply{200,"{\"version\":1,\"pairId\":\""+id+"\",\"devicePublicKey\":\""+dev+"\",\"serverPublicKey\":\""+server+"\",\"ownerScope\":\""+owner+"\",\"expires\":"+std::to_string(base+PairingOfferTtlMs)+"}"}:Reply{403,"{}"};
  if(p=="/durable/device/pair/confirm"){++confirmations;return Reply{};}
  assert(p=="/durable/device/pair/state");return active?Reply{200,"{\"phase\":\"active\",\"durable\":true}"}:Reply{200,"{\"phase\":\"active\"}"};};
 {DurableLink link(storage);Enrollment e(link,crypto,tx,origin);storage.protected_=false;assert(!e.begin(base));storage.protected_=true;assert(e.begin(base));assert(!e.publicOffer().empty());ready=true;
  assert(e.poll(base)==EnrollmentStep::Compare);assert(e.comparisonCode()=="123456");assert(e.confirmCompared("123456",base+1));assert(!e.confirmCompared("123456",base+2));assert(confirmations==1);
  assert(e.poll(base+2200)==EnrollmentStep::WaitingActivation&&!storage.present);active=true;assert(e.poll(base+4200)==EnrollmentStep::Active&&storage.present&&link.active());assert(!e.begin(base+5000));}
 {DurableLink l(storage);Enrollment e(l,crypto,tx,origin);assert(e.restore());assert(e.poll(base+86400000)==EnrollmentStep::Active);assert(l.linked()->reader[0]==0xab&&l.linked()->status[0]==0xcd);assert(!e.begin(base+86400000));}
 // Real OpenSSL GCM encryption via existing native fixture with exact envelope;
 // malformed scene is denied by validation, before any sequence is committed.
 auto decoder=nativeDecoder(ddmail::psa_decipher,sceneFixture);std::string wire;uint64_t elapsed=0;
 assert(ddmail::phone_voice_reply_site_post(origin,"{\"box\":\""+id+"\",\"request_id\":\""+std::string(32,'b')+"\",\"ts\":0,\"nonce\":\"x\",\"proof\":\"x\"}",base+4600,wire,elapsed));
 ddprod::Key key{};key.fill(0xcd);Decoded d;assert(!decoder(wire,id,key,base+4600,0,std::string(32,'b'),d));
 // Independently encrypted valid declarative fixture from Node below.
 std::string valid;std::getline(std::cin,valid);assert(!valid.empty());assert(decoder(valid,id,key,base+4600,0,std::string(32,'b'),d)&&d.seq==2&&d.view.find("Synthetic Jupiter")!=std::string::npos);
 assert(!decoder(valid,id,key,base+4600,2,std::string(32,'b'),d));assert(!decoder(valid,id,key,base+4600,0,std::string(32,'9'),d));assert(!decoder(valid,id,key,base+4600,0,"",d));assert(!decoder(valid,id,key,base+104300,0,std::string(32,'b'),d));
 const std::string dashboard=R"({"version":1,"work":[{"title":"Synthetic task","detail":"Test only","blocked":false}],"reminders":[],"actions":[],"reports":[],"usage":null,"completed":[]})";
 assert(validateNativeStatus(dashboard));assert(!validateNativeStatus(R"({"version":1,"work":[],"reminders":[],"actions":[],"reports":[],"usage":{"label":"Test","percent":101,"reset_seconds":10}})"));
 std::cout<<"PASS recovered native enrollment adapters: protected storage gate, exact durable activation, one approval across restart; actual wire GCM decode, replay/expiry/request/scene validation\n";
}
