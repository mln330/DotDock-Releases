// State-machine fixture only. Stubbed crypto/transport on host; real P-256
// and HTTPS use the ESP-IDF implementation, not these test substitutions.
#include "native-pairing-client.hpp"
#include <cassert>
#include <iostream>
#include <vector>
#include <openssl/hmac.h>
#include <openssl/evp.h>
using namespace ddmail;
static unsigned calls=0,confirmations=0,requests=0,voiceCalls=0;static bool voiceLost=false,voiceBad=false,voiceExpired=false,voiceWrongView=false,voiceTamper=false;static unsigned voiceReads=0;static bool wrongReply=false;static std::string lastRequest;static bool ownerReady=false,active=false,malformed=false,dropConfirm=false;
static constexpr auto base=1800000000000ULL;
static std::string origin="https://fake.chatgpt.site",id(32,'a'),dev="04"+std::string(128,'b'),server="04"+std::string(128,'c'),owner(64,'d');
namespace ddmail {
void PairingEphemeral::cancel(){handle_=0;offer_={};}
bool PairingEphemeral::begin(uint64_t now,PairingOffer& o){cancel();handle_=1;offer_={id,dev,now+PairingOfferTtlMs};o=offer_;return true;}
bool PairingEphemeral::accept(const PairingResponse& r,uint64_t now,PairingSecrets& s){if(!handle_||r.pairId!=id||r.devicePublicKey!=dev||r.serverPublicKey!=server||r.ownerScope!=owner||r.expires!=offer_.expires||now>=r.expires){cancel();return false;}s.clear();s.pairId=id;s.ownerScope=owner;s.reader.fill(0xab);s.status.fill(0xcd);s.transcriptHash=std::string(64,'e');s.code="123456";cancel();return true;}
bool pairingDeviceProof(const PairingSecrets& s,std::string_view code,std::string& proof){if(code!=s.code)return false;proof=std::string(64,'f');return true;}
bool pairingPhaseProof(const PairingSecrets& s,uint64_t,std::string_view nonce,std::string& proof){if(s.pairId!=id||nonce.size()!=32)return false;proof=std::string(64,'a');return true;}
bool psa_hmac(std::span<const uint8_t,32> key,std::string_view msg,std::array<uint8_t,32>& out){
    unsigned len=0;return HMAC(EVP_sha256(),key.data(),32,reinterpret_cast<const unsigned char*>(msg.data()),msg.size(),out.data(),&len)!=nullptr&&len==32;
}
bool phone_voice_site_post(std::string_view o,std::string_view json,uint64_t t,std::string& out,uint64_t& elapsed){
    ++voiceCalls;out.clear();elapsed=5;assert(o==origin);
    auto v=wisp::from_json(json,3);assert(v&&v.value().as_map().size()==4);
    auto msg=v.value();assert(msg.find("box")->as_string()==id);assert(msg.find("nonce")->as_string()=="07070707070707070707070707070707");
    // Known HMAC generated independently by Python over exact Site contract.
    if(t==base+4300)assert(msg.find("proof")->as_string()=="7fc2ac594177f2db75ba8616fae21e8e3f9977659717147ef48fd92e47a781ef");
    if(voiceLost)return false;
    if(voiceBad){out="{\"state\":\"requested\",\"request_id\":\"bad\",\"expires\":"+std::to_string(t+100000)+"}";return true;}
    out="{\"state\":\"requested\",\"request_id\":\""+std::string(32,'b')+"\",\"expires\":"+std::to_string(voiceExpired?t+4:t+100000)+"}";return true;
}
bool psa_decipher(std::span<const uint8_t,32> key,std::span<const uint8_t,12> iv,std::string_view aad,std::span<const uint8_t> cipher,std::span<const uint8_t,16> tag,std::span<uint8_t> output,size_t& len){
    auto* c=EVP_CIPHER_CTX_new();if(!c)return false;int n=0,total=0;
    bool ok=EVP_DecryptInit_ex(c,EVP_aes_256_gcm(),nullptr,key.data(),iv.data())==1&&EVP_DecryptUpdate(c,nullptr,&n,reinterpret_cast<const unsigned char*>(aad.data()),aad.size())==1&&EVP_DecryptUpdate(c,output.data(),&n,cipher.data(),cipher.size())==1;
    total=n;ok=ok&&EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,16,const_cast<uint8_t*>(tag.data()))==1&&EVP_DecryptFinal_ex(c,output.data()+total,&n)==1;len=total+n;EVP_CIPHER_CTX_free(c);return ok;
}
static std::string fh(std::span<const uint8_t> a){const char* d="0123456789abcdef";std::string o;for(uint8_t b:a){o+=d[b>>4];o+=d[b&15];}return o;}
bool phone_voice_reply_site_post(std::string_view o,std::string_view json,uint64_t t,std::string& wire,uint64_t& elapsed){
    ++voiceReads;elapsed=5;auto v=wisp::from_json(json,3);assert(o==origin&&v&&v.value().as_map().size()==5);
    assert(v.value().find("request_id")->as_string()==std::string(32,'b'));
    if(t==base+4400)assert(v.value().find("proof")->as_string()=="d9724a0fffabd3628517ae4b179790abeab2ae21e1b2a61b6a2a4a43bc590d11");
    std::array<uint8_t,32> key{};key.fill(0xcd);std::array<uint8_t,12> iv{};iv.fill(0x53);std::array<uint8_t,16> tag{};
    const std::string aad="[1,\""+id+"\",1,"+std::to_string(t)+","+std::to_string(base+104300)+"]";
    std::string plain="{\"version\":2,\"view_id\":\"voice-"+std::string(32,voiceWrongView?'9':'b')+"\"}";
    std::vector<uint8_t> cipher(plain.size()+16);auto* ec=EVP_CIPHER_CTX_new();int n=0,total=0;
    assert(EVP_EncryptInit_ex(ec,EVP_aes_256_gcm(),nullptr,key.data(),iv.data())==1);
    assert(EVP_EncryptUpdate(ec,nullptr,&n,reinterpret_cast<const unsigned char*>(aad.data()),aad.size())==1);
    assert(EVP_EncryptUpdate(ec,cipher.data(),&n,reinterpret_cast<const unsigned char*>(plain.data()),plain.size())==1);total=n;
    assert(EVP_EncryptFinal_ex(ec,cipher.data()+total,&n)==1);total+=n;assert(EVP_CIPHER_CTX_ctrl(ec,EVP_CTRL_GCM_GET_TAG,16,tag.data())==1);EVP_CIPHER_CTX_free(ec);cipher.resize(total);if(voiceTamper)tag[0]^=1;
    wire="[1,\""+id+"\",1,"+std::to_string(t)+","+std::to_string(base+104300)+",\""+fh(iv)+"\",\""+fh(cipher)+"\",\""+fh(tag)+"\"]";return true;
}
bool request_test_dashboard(const TestRead& c,std::string& requestId){assert(c.origin==origin&&c.box==id&&c.sample>=1&&c.sample<=2);++requests;lastRequest=std::string(32,requests==1?'1':'2');requestId=lastRequest;return true;}
bool read_test_dashboard(const TestRead& c,std::string& output,uint64_t& seq){assert(c.origin==origin&&c.box==id&&c.last==requests-1);seq=c.last+1;output="{\"version\":2,\"view_id\":\"qa-"+std::string(wrongReply?std::string(32,'9'):lastRequest)+"\"}";return true;}
bool synthetic_site_post(std::string_view o,std::string_view path,std::string_view json,uint64_t,int expected,size_t max,std::string& out){++calls;assert(o==origin&&expected==200&&max<=1024);out.clear();auto v=wisp::from_json(json,2);assert(v&&v.value().find("pair_id")&&v.value().find("pair_id")->as_string()==id);if(path=="/device/pair/response"){assert(v.value().as_map().size()==1);if(!ownerReady)return false;out=malformed?"{\"unexpected\":1}":"{\"version\":1,\"pairId\":\""+id+"\",\"devicePublicKey\":\""+dev+"\",\"serverPublicKey\":\""+server+"\",\"ownerScope\":\""+owner+"\",\"expires\":1800000300000}";return true;}if(path=="/device/pair/confirm"){++confirmations;assert(v.value().as_map().size()==2&&v.value().find("proof")->as_string()==std::string(64,'f'));if(dropConfirm)return false;out="{\"phase\":\"pending\"}";return true;}assert(path=="/device/pair/state"&&v.value().as_map().size()==4&&v.value().find("proof")->as_string()==std::string(64,'a'));if(!active)return false;out="{\"phase\":\"active\"}";return true;}
}
int main(){PairCommand cmd;assert(parse_pair_command("{\"action\":\"begin\",\"origin\":\"https://fake.chatgpt.site\",\"utc_ms\":1800000000000}",cmd));assert(!parse_pair_command("{\"action\":\"poll\",\"reader\":\"x\",\"utc_ms\":1800000000000}",cmd));assert(!synthetic_site_origin("https://fake.chatgpt.site.evil.com"));assert(!synthetic_site_origin("https://x.chatgpt.site/path"));assert(!synthetic_site_origin("http://x.chatgpt.site"));PairingClient c;assert(c.begin(origin,base));auto q=wisp::from_json(c.public_offer_json(),2);assert(q&&q.value().as_map().size()==4&&!q.value().find("code"));assert(c.poll(base)==PairStep::WaitingOwner&&calls==1);assert(c.poll(base+1000)==PairStep::WaitingOwner&&calls==1);ownerReady=true;assert(c.poll(base+2000)==PairStep::Compare&&calls==2&&c.compare_code()=="123456");assert(c.poll(base+2500)==PairStep::Compare&&calls==2);assert(!c.accept_code("000000",base+3000)&&confirmations==0&&c.step()==PairStep::Failed);assert(c.begin(origin,base));assert(c.poll(base)==PairStep::Compare);dropConfirm=true;assert(c.accept_code("123456",base+100)&&confirmations==1&&c.step()==PairStep::WaitingActivation);assert(!c.accept_code("123456",base+200)&&confirmations==1);assert(c.poll(base+2000)==PairStep::WaitingActivation);assert(c.poll(base+2100)==PairStep::WaitingActivation);active=true;assert(c.poll(base+4100)==PairStep::Active&&c.compare_code().empty());std::string b,req,payload;uint64_t seq=0;
assert(!c.fetch_sample(base+4200,payload,seq,req));assert(c.request_sample(1,base+4300,b,req)&&b==id);assert(!c.request_sample(2,base+4400,b,req));wrongReply=true;assert(!c.fetch_sample(base+4500,payload,seq,req)&&payload.empty());wrongReply=false;assert(c.fetch_sample(base+4600,payload,seq,req)&&seq==1&&req==std::string(32,'1'));assert(!c.fetch_sample(base+4700,payload,seq,req));assert(c.request_sample(2,base+4800,b,req));assert(c.fetch_sample(base+4900,payload,seq,req)&&seq==2&&req==std::string(32,'2'));c.cancel();assert(c.step()==PairStep::Idle);assert(c.begin(origin,base));malformed=true;assert(c.poll(base)==PairStep::Failed);malformed=false;assert(c.begin(origin,base));assert(c.poll(base+PairingOfferTtlMs)==PairStep::Failed);assert(c.begin(origin,base));assert(c.poll(base-1)==PairStep::Failed);assert(c.begin(origin,base));assert(c.poll(base+150000)==PairStep::Compare);assert(c.accept_code("123456",base+275000));assert(c.poll(base+277000)==PairStep::Active);
auto callsBefore=calls,requestsBefore=requests;
assert(c.poll(base+PairingOfferTtlMs-1)==PairStep::Active);
assert(!c.request_sample(1,base+PairingOfferTtlMs,b,req)&&c.step()==PairStep::Failed);
assert(calls==callsBefore&&requests==requestsBefore);
c.cancel();assert(c.begin(origin,base));assert(c.poll(base+150000)==PairStep::Compare);assert(!c.accept_code("123456",base+PairingOfferTtlMs)&&c.step()==PairStep::Failed);// New real request never falls through to the old two sample selectors.
uint64_t expiry=0;auto ready=[&](){c.cancel();assert(c.begin(origin,base));assert(c.poll(base)==PairStep::Compare);assert(c.accept_code("123456",base+100));assert(c.poll(base+4100)==PairStep::Active);};
assert(parse_pair_command("{\"action\":\"phone_voice\",\"utc_ms\":1800000000000}",cmd));
assert(!parse_pair_command("{\"action\":\"phone_voice\",\"utc_ms\":1800000000000,\"sample\":1}",cmd));
c.cancel();assert(!c.request_phone_voice(base,req,expiry)&&voiceCalls==0);
ready();assert(c.request_phone_voice(base+4300,req,expiry)&&req==std::string(32,'b')&&expiry==base+104300&&voiceCalls==1);
assert(!c.request_phone_voice(base+4400,req,expiry)&&req.empty()&&expiry==0&&voiceCalls==1);
assert(!c.request_sample(1,base+4500,b,req));
ready();voiceLost=true;assert(!c.request_phone_voice(base+4300,req,expiry)&&voiceCalls==2);voiceLost=false;assert(!c.request_phone_voice(base+4400,req,expiry)&&voiceCalls==2);
ready();voiceBad=true;assert(!c.request_phone_voice(base+4300,req,expiry)&&voiceCalls==3);voiceBad=false;assert(!c.request_phone_voice(base+4400,req,expiry)&&voiceCalls==3);
ready();voiceExpired=true;assert(!c.request_phone_voice(base+4300,req,expiry)&&voiceCalls==4);voiceExpired=false;
ready();assert(!c.request_phone_voice(base+PairingOfferTtlMs,req,expiry)&&voiceCalls==4);
ready();assert(!c.request_phone_voice(base-1,req,expiry)&&voiceCalls==4);
ready();assert(c.request_phone_voice(base+4300,req,expiry));
voiceWrongView=true;assert(!c.fetch_phone_voice(base+4400,payload,seq,req)&&payload.empty()&&voiceReads==1);voiceWrongView=false;
voiceTamper=true;assert(!c.fetch_phone_voice(base+4500,payload,seq,req)&&payload.empty()&&voiceReads==2);voiceTamper=false;
assert(c.fetch_phone_voice(base+4600,payload,seq,req)&&seq==1&&req==std::string(32,'b')&&voiceReads==3);
assert(!c.fetch_phone_voice(base+4700,payload,seq,req)&&voiceReads==3);
ready();assert(c.request_phone_voice(base+4300,req,expiry));assert(!c.fetch_phone_voice(expiry,payload,seq,req)&&voiceReads==3);
std::cout<<"PASS actual HMAC and AES-GCM native voice reply, wrong view ID, tamper/replay/expired denial\n";
std::cout<<"PASS dedicated phone-voice request actual HMAC byte parity, exact receipt, no retry on lost/malformed/expired, no sample fallback, expiry and clock checks\n";
std::cout<<"PASS native pairing state machine: bounded polling, exact offer, explicit comparison, lost confirmation response, active proof, exact paired request/reply ID, cancel/expiry/backwards-clock rejection (mock transport/crypto)\n";}
