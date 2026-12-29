#include "native-pairing-client.hpp"
#include "esp_random.h"
namespace ddmail {
namespace {
std::string tohex(std::span<const uint8_t> a){const char* d="0123456789abcdef";std::string s;s.reserve(a.size()*2);for(auto v:a){s+=d[v>>4];s+=d[v&15];}return s;}
bool code_ok(std::string_view s){if(s.size()!=6)return false;for(char c:s)if(c<'0'||c>'9')return false;return true;}
bool parse_response(std::string_view raw,PairingResponse& r){
    if(raw.empty()||raw.size()>1024||raw.find('\0')!=raw.npos)return false;
    auto doc=wisp::from_json(raw,2);
    if(!doc||doc.value().type()!=wisp::Value::Type::Map||doc.value().as_map().size()!=6)return false;
    const auto& v=doc.value();auto* version=v.find("version");auto* id=v.find("pairId");auto* device=v.find("devicePublicKey");auto* server=v.find("serverPublicKey");auto* owner=v.find("ownerScope");auto* expires=v.find("expires");uint64_t n=0;
    if(!version||!id||!device||!server||!owner||!expires||!integer(*version,n)||n!=1||!integer(*expires,r.expires))return false;
    for(auto* p:{id,device,server,owner})if(p->type()!=wisp::Value::Type::String)return false;
    r.pairId=id->as_string();r.devicePublicKey=device->as_string();r.serverPublicKey=server->as_string();r.ownerScope=owner->as_string();return true;
}
bool phase(std::string_view raw,std::string_view expected){if(raw.empty()||raw.size()>128)return false;
    auto doc=wisp::from_json(raw,2);if(!doc||doc.value().type()!=wisp::Value::Type::Map||doc.value().as_map().size()!=1)return false;auto* p=doc.value().find("phase");return p&&p->type()==wisp::Value::Type::String&&p->as_string()==expected;}
}
const char* pairing_step_name(PairStep s){switch(s){case PairStep::Idle:return "idle";case PairStep::WaitingOwner:return "waiting_owner";case PairStep::Compare:return "compare";case PairStep::WaitingActivation:return "waiting_activation";case PairStep::Active:return "active";default:return "failed";}}
bool parse_pair_command(std::string_view raw,PairCommand& out){
    out={};if(raw.empty()||raw.size()>512||raw.find('\0')!=raw.npos)return false;
    auto doc=wisp::from_json(raw,2);
    if(!doc||doc.value().type()!=wisp::Value::Type::Map)return false;
    const auto& v=doc.value();auto* a=v.find("action");auto* t=v.find("utc_ms");
    if(!a||!t||a->type()!=wisp::Value::Type::String||!integer(*t,out.utc_ms)||out.utc_ms<1600000000000ULL||out.utc_ms>MaxExact-PairingOfferTtlMs)return false;
    out.action=a->as_string();auto size=v.as_map().size();
    if(out.action=="begin"){auto* o=v.find("origin");if(size!=3||!o||o->type()!=wisp::Value::Type::String||!synthetic_site_origin(o->as_string()))return false;out.origin=o->as_string();return true;}
    if(out.action=="confirm"){auto* c=v.find("code");if(size!=3||!c||c->type()!=wisp::Value::Type::String||!code_ok(c->as_string()))return false;out.code=c->as_string();return true;}
    if(out.action=="request"){auto* sample=v.find("sample");uint64_t n=0;if(size!=3||!sample||!integer(*sample,n)||(n!=1&&n!=2))return false;out.sample=unsigned(n);return true;}
    return size==2&&(out.action=="poll"||out.action=="cancel"||out.action=="read"||out.action=="event"||out.action=="phone_voice"||out.action=="phone_voice_read");
}
void PairingClient::cancel(){ephemeral_.cancel();secrets_.clear();offer_={};origin_.clear();step_=PairStep::Idle;lastUtc_=nextPoll_=lastSeq_=phoneVoiceExpires_=0;pendingId_.clear();phoneVoiceId_.clear();phoneVoiceAttempted_=false;
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
 eventPump_.clear();
#endif
}
void PairingClient::fail(){cancel();step_=PairStep::Failed;}
bool PairingClient::time_valid(uint64_t now){if(now<lastUtc_||now<1600000000000ULL||now>MaxExact-15000||!offer_.expires||now>=offer_.expires){fail();return false;}lastUtc_=now;return true;}
bool PairingClient::begin(std::string_view origin,uint64_t now){cancel();if(!synthetic_site_origin(origin)||!ephemeral_.begin(now,offer_)){fail();return false;}origin_=origin;lastUtc_=now;nextPoll_=now;step_=PairStep::WaitingOwner;return true;}
std::string PairingClient::public_offer_json() const{if(step_!=PairStep::WaitingOwner)return {};return "{\"version\":1,\"pairId\":\""+offer_.pairId+"\",\"devicePublicKey\":\""+offer_.devicePublicKey+"\",\"expires\":"+std::to_string(offer_.expires)+"}";}
PairStep PairingClient::poll(uint64_t now){
    if(step_==PairStep::Idle||step_==PairStep::Failed)return step_;
    if(!time_valid(now)||step_==PairStep::Active)return step_;
    if(step_==PairStep::Compare||now<nextPoll_)return step_;
    nextPoll_=now+2000;
    std::string raw;
    if(step_==PairStep::WaitingOwner){
        if(!synthetic_site_post(origin_,"/device/pair/response","{\"pair_id\":\""+offer_.pairId+"\"}",now,200,1024,raw))return step_;
        PairingResponse r{};if(!parse_response(raw,r)||!ephemeral_.accept(r,now,secrets_)){fail();return step_;}step_=PairStep::Compare;return step_;
    }
    if(step_==PairStep::WaitingActivation){
        std::array<uint8_t,16> n{};esp_fill_random(n.data(),n.size());const auto nonce=tohex(n);std::string proof;
        if(!pairingPhaseProof(secrets_,now,nonce,proof)){fail();return step_;}
        const auto body="{\"pair_id\":\""+offer_.pairId+"\",\"ts\":"+std::to_string(now)+",\"nonce\":\""+nonce+"\",\"proof\":\""+proof+"\"}";
        if(synthetic_site_post(origin_,"/device/pair/state",body,now,200,128,raw)&&phase(raw,"active")){step_=PairStep::Active;secrets_.code.clear();}
    }return step_;
}
bool PairingClient::accept_code(std::string_view confirmedCode,uint64_t now){
    if(step_!=PairStep::Compare||!time_valid(now))return false;
    std::string proof;if(!code_ok(confirmedCode)||!pairingDeviceProof(secrets_,confirmedCode,proof)){fail();return false;}
    // The proof is single-use. If the response is lost, do not repeat it;
    // query the independently authenticated active state until expiry instead.
    step_=PairStep::WaitingActivation;nextPoll_=now+2000;std::string raw;
    const auto body="{\"pair_id\":\""+offer_.pairId+"\",\"proof\":\""+proof+"\"}";
    synthetic_site_post(origin_,"/device/pair/confirm",body,now,200,128,raw);
    return true;
}

bool PairingClient::active_time_valid(uint64_t now){return step_==PairStep::Active&&time_valid(now);}
void PairingClient::paired_context(TestRead& c,uint64_t now) const{c.origin=origin_;c.box=secrets_.pairId;c.reader=secrets_.reader;c.status=secrets_.status;c.utc_ms=now;c.last=lastSeq_;}
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
EventPumpResult PairingClient::poll_event(uint64_t now){
 if(!active_time_valid(now))return EventPumpResult::Failed;
 return eventPump_.once(origin_,secrets_.reader,secrets_.ownerScope,secrets_.pairId,now);
}
#endif
bool PairingClient::request_phone_voice(uint64_t now,std::string& requestId,uint64_t& expires){
    requestId.clear();expires=0;
    if(!active_time_valid(now)||!pendingId_.empty()||phoneVoiceAttempted_)return false;
    // Distinguish real phone-voice from the two fixed QA sample selectors.
    // Burn the attempt before transport, including a lost response. No caller
    // supplied key or request ID; use paired identity and trusted clock only.
    phoneVoiceAttempted_=true;
    std::array<uint8_t,16> idBytes{},nonce{};
    std::array<uint8_t,32> ownerBytes{},tag{};
    if(!hex(secrets_.pairId,idBytes)||!hex(secrets_.ownerScope,ownerBytes))return false;
    esp_fill_random(nonce.data(),nonce.size());
    const auto n=tohex(nonce),ts=std::to_string(now);
    if(!psa_hmac(secrets_.reader,"dotdock/phone-voice/v1\nrequest\n"+origin_+"\n"+secrets_.ownerScope+"\n"+secrets_.pairId+"\n"+ts+"\n"+n+"\n",tag)){wipe(tag);return false;}
    const std::string body="{\"box\":\""+secrets_.pairId+"\",\"ts\":"+ts+",\"nonce\":\""+n+"\",\"proof\":\""+tohex(tag)+"\"}";
    wipe(tag);std::string raw;uint64_t elapsed=0;
    if(!phone_voice_site_post(origin_,body,now,raw,elapsed)||elapsed>15000||!active_time_valid(now+elapsed)||raw.size()>192)return false;
    auto doc=wisp::from_json(raw,2);
    if(!doc||doc.value().type()!=wisp::Value::Type::Map||doc.value().as_map().size()!=3)return false;
    const auto* state=doc.value().find("state"),*rid=doc.value().find("request_id"),*until=doc.value().find("expires");
    uint64_t end=0;
    if(!state||!rid||!until||state->type()!=wisp::Value::Type::String||state->as_string()!="requested"||rid->type()!=wisp::Value::Type::String||!hex(rid->as_string(),idBytes)||!integer(*until,end)||end<=now+elapsed||end>now+elapsed+120000||end>offer_.expires)return false;
    phoneVoiceId_=rid->as_string();phoneVoiceExpires_=end;requestId=phoneVoiceId_;expires=phoneVoiceExpires_;return true;
}
bool PairingClient::fetch_phone_voice(uint64_t now,std::string& output,uint64_t& sequence,std::string& requestId){
    output.clear();sequence=0;requestId.clear();
    if(!active_time_valid(now)||phoneVoiceId_.empty()||now>=phoneVoiceExpires_||lastSeq_>=100)return false;
    std::array<uint8_t,16> random{};std::array<uint8_t,32> tag{};
    esp_fill_random(random.data(),random.size());const auto nonce=tohex(random),ts=std::to_string(now);
    if(!psa_hmac(secrets_.reader,"dotdock/phone-voice/v1\nreply\n"+origin_+"\n"+secrets_.ownerScope+"\n"+secrets_.pairId+"\n"+ts+"\n"+nonce+"\n"+phoneVoiceId_,tag)){wipe(tag);return false;}
    const std::string body="{\"box\":\""+secrets_.pairId+"\",\"ts\":"+ts+",\"nonce\":\""+nonce+"\",\"proof\":\""+tohex(tag)+"\",\"request_id\":\""+phoneVoiceId_+"\"}";
    wipe(tag);std::string wire;uint64_t elapsed=0;
    if(!phone_voice_reply_site_post(origin_,body,now,wire,elapsed)||elapsed>15000||!active_time_valid(now+elapsed)||now+elapsed>=phoneVoiceExpires_)return false;
    std::vector<uint8_t> plain(MaxPlain);Opened result;
    const bool valid=open(wire,secrets_.pairId,secrets_.status,now+elapsed,lastSeq_,psa_decipher,plain,result);
    if(valid&&result.expires<=phoneVoiceExpires_&&result.sequence==lastSeq_+1){
        const std::string text(reinterpret_cast<const char*>(plain.data()),result.length);
        auto doc=wisp::from_json(text,12);const auto* view=(doc&&doc.value().type()==wisp::Value::Type::Map)?doc.value().find("view_id"):nullptr;
        if(view&&view->type()==wisp::Value::Type::String&&view->as_string()=="voice-"+phoneVoiceId_){
            output=text;sequence=result.sequence;lastSeq_=sequence;requestId=phoneVoiceId_;phoneVoiceId_.clear();phoneVoiceExpires_=0;wipe(plain);return true;
        }
    }
    wipe(plain);return false;
}
bool PairingClient::request_sample(unsigned sample,uint64_t now,std::string& box,std::string& requestId){
    box.clear();requestId.clear();if(!active_time_valid(now)||!pendingId_.empty()||phoneVoiceAttempted_||(sample!=1&&sample!=2))return false;
    TestRead c;paired_context(c,now);c.sample=sample;const bool ok=request_test_dashboard(c,requestId);wipe(c.reader);wipe(c.status);if(!ok)return false;
    pendingId_=requestId;box=secrets_.pairId;return true;
}
bool PairingClient::fetch_sample(uint64_t now,std::string& output,uint64_t& sequence,std::string& requestId){
    output.clear();sequence=0;requestId.clear();if(!active_time_valid(now)||pendingId_.empty()||lastSeq_>=100)return false;
    TestRead c;paired_context(c,now);const bool ok=read_test_dashboard(c,output,sequence);wipe(c.reader);wipe(c.status);
    const auto doc=wisp::from_json(output,12);const auto* view=(doc&&doc.value().type()==wisp::Value::Type::Map)?doc.value().find("view_id"):nullptr;
    const bool match=view&&view->type()==wisp::Value::Type::String&&view->as_string()=="qa-"+pendingId_;
    if(!ok||!match||sequence!=lastSeq_+1){for(volatile char& x:output)x=0;output.clear();sequence=0;return false;}
    lastSeq_=sequence;requestId=pendingId_;pendingId_.clear();return true;
}
}
