#include "native-client.hpp"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_random.h"
#include "esp_timer.h"
#include <sys/time.h>
#include <cstdio>
#include <cstring>
namespace ddmail {
bool parse_test_read(std::string_view raw,TestRead& out){
    if(raw.empty()||raw.size()>512||raw.find('\0')!=raw.npos)return false;
    auto doc=wisp::from_json(raw,2);
    if(!doc||doc.value().type()!=wisp::Value::Type::Map||(doc.value().as_map().size()!=6&&doc.value().as_map().size()!=7))return false;
    const auto& v=doc.value();const auto* origin=v.find("origin"),*box=v.find("box"),*reader=v.find("reader"),*status=v.find("status"),*utc=v.find("utc_ms"),*last=v.find("last_seq");
    if(!origin||!box||!reader||!status||!utc||!last)return false;
    for(const auto* p:{origin,box,reader,status})if(p->type()!=wisp::Value::Type::String)return false;
    std::array<uint8_t,16> boxBytes{};
    if(!synthetic_site_origin(origin->as_string())||!hex(box->as_string(),boxBytes)||
       !integer(*utc,out.utc_ms)||out.utc_ms<1600000000000ULL||out.utc_ms>MaxExact-10000||
       !integer(*last,out.last)||!hex(reader->as_string(),out.reader)||!hex(status->as_string(),out.status))return false;
    if(const auto* sample=v.find("sample")){
        uint64_t n=0;if(!integer(*sample,n)||(n!=1&&n!=2))return false;out.sample=unsigned(n);
    }else if(v.as_map().size()!=6)return false;
    out.origin=origin->as_string();out.box=box->as_string();return true;
}
static std::string ashex(std::span<const uint8_t> a){
    static constexpr char table[]="0123456789abcdef";std::string out(a.size()*2,'0');
    for(size_t i=0;i<a.size();++i){out[i*2]=table[a[i]>>4];out[i*2+1]=table[a[i]&15];}return out;
}
struct Buffer{std::string body;size_t cap=MaxWire;int64_t start=0;bool overflow=false,content_type=false,type_seen=false,duplicate_type=false;};
static esp_err_t event(esp_http_client_event_t* e){
    auto& b=*static_cast<Buffer*>(e->user_data);
    if(esp_timer_get_time()-b.start>15000000){b.overflow=true;return ESP_FAIL;}
    if(e->event_id==HTTP_EVENT_ON_HEADER&&e->header_key&&strcasecmp(e->header_key,"Content-Type")==0){
        if(b.type_seen)b.duplicate_type=true;
        b.type_seen=true;
        b.content_type=e->header_value&&strcmp(e->header_value,"application/json")==0;
    }
    if(e->event_id==HTTP_EVENT_ON_DATA){
        if(e->data_len<0||b.body.size()>b.cap||size_t(e->data_len)>b.cap-b.body.size()){b.overflow=true;return ESP_FAIL;}
        b.body.append(static_cast<const char*>(e->data),size_t(e->data_len));
    }
    return ESP_OK;
}
static bool post(const TestRead& c,std::string_view path,std::string json,int expected,Buffer& body,uint64_t& elapsed_ms){
    // Commissioning time supplied locally. No general account token on device.
    timeval tv{};tv.tv_sec=time_t(c.utc_ms/1000);tv.tv_usec=(c.utc_ms%1000)*1000;
    if(settimeofday(&tv,nullptr)!=0)return false;
    const int64_t start=esp_timer_get_time();body.start=start;
    const auto url=c.origin+std::string(path);
    esp_http_client_config_t cfg{};
    cfg.url=url.c_str();cfg.method=HTTP_METHOD_POST;cfg.timeout_ms=8000;cfg.event_handler=event;cfg.user_data=&body;
    cfg.crt_bundle_attach=esp_crt_bundle_attach;cfg.disable_auto_redirect=true;cfg.max_redirection_count=0;
    cfg.buffer_size=2048;cfg.buffer_size_tx=1024;
    auto client=esp_http_client_init(&cfg);if(!client)return false;
    esp_http_client_set_header(client,"Content-Type","application/json");
    esp_http_client_set_post_field(client,json.data(),json.size());
    const auto rc=esp_http_client_perform(client);const auto code=esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    const auto elapsed=esp_timer_get_time()-start;
    if(rc!=ESP_OK||code!=expected||elapsed<0||elapsed>15000000||body.overflow||!body.content_type||body.duplicate_type)return false;
    elapsed_ms=uint64_t(elapsed/1000);return true;
}
bool synthetic_site_post(std::string_view origin,std::string_view path,std::string_view json,uint64_t utc,int expected,std::size_t maxResponse,std::string& output){
    output.clear();if(!synthetic_site_origin(origin)||utc<1600000000000ULL||utc>MaxExact-15000||json.empty()||json.size()>1024||maxResponse==0||maxResponse>1024||expected!=200||
       (path!="/device/pair/response"&&path!="/device/pair/confirm"&&path!="/device/pair/state"))return false;
    TestRead context;context.origin=std::string(origin);context.utc_ms=utc;Buffer body;body.cap=maxResponse;uint64_t elapsed=0;
    if(!post(context,path,std::string(json),expected,body,elapsed)||body.body.size()>maxResponse)return false;
    output=std::move(body.body);return true;
}
// Dedicated voice request only; exact TLS origin, no automatic redirect.
bool phone_voice_site_post(std::string_view origin,std::string_view json,uint64_t utc,std::string& output,uint64_t& elapsed){
    output.clear();elapsed=0;
    if(!synthetic_site_origin(origin)||utc<1600000000000ULL||utc>MaxExact-15000||json.empty()||json.size()>512)return false;
    TestRead context;context.origin=std::string(origin);context.utc_ms=utc;Buffer body;body.cap=192;
    if(!post(context,"/device/voice/request",std::string(json),202,body,elapsed)||body.body.size()>192)return false;
    output=std::move(body.body);return true;
}
bool phone_voice_reply_site_post(std::string_view origin,std::string_view json,uint64_t utc,std::string& output,uint64_t& elapsed){
    output.clear();elapsed=0;
    if(!synthetic_site_origin(origin)||utc<1600000000000ULL||utc>MaxExact-15000||json.empty()||json.size()>512)return false;
    TestRead context;context.origin=std::string(origin);context.utc_ms=utc;Buffer body;body.cap=MaxWire;
    if(!post(context,"/device/voice/reply",std::string(json),200,body,elapsed)||body.body.size()>MaxWire)return false;
    output=std::move(body.body);return true;
}
bool event_site_post(std::string_view origin,std::string_view path,std::string_view json,uint64_t utc,std::string& output,uint64_t& elapsed){
    output.clear();elapsed=0;
    if(!synthetic_site_origin(origin)||utc<1600000000000ULL||utc>MaxExact-15000||json.empty()||json.size()>8192||(path!="/device/event/pull"&&path!="/device/event/receipt"))return false;
    TestRead context;context.origin=std::string(origin);context.utc_ms=utc;Buffer body;body.cap=8192;
    if(!post(context,path,std::string(json),200,body,elapsed)||body.body.size()>8192)return false;
    output=std::move(body.body);return true;
}
static bool form(const TestRead& c,bool requesting,std::string& json){
    if(!synthetic_site_origin(c.origin)||c.utc_ms<1600000000000ULL||(requesting&&(c.sample!=1&&c.sample!=2)))return false;
    std::array<uint8_t,16> nonce{};esp_fill_random(nonce.data(),nonce.size());
    const auto n=ashex(nonce),ts=std::to_string(c.utc_ms),sample=std::to_string(c.sample);
    std::array<uint8_t,32> tag{};
    if(!psa_hmac(c.reader,std::string(requesting?"request\n":"read\n")+c.box+"\n"+ts+"\n"+n+(requesting?"\n"+sample:""),tag))return false;
    json="{\"box\":\""+c.box+"\",\"ts\":"+ts+",\"nonce\":\""+n+"\",\"proof\":\""+ashex(tag)+"\""+(requesting?",\"sample\":"+sample:"")+"}";
    wipe(tag);return true;
}
bool request_test_dashboard(const TestRead& c,std::string& request_id){
    request_id.clear();std::string json;if(!form(c,true,json))return false;
    Buffer body;uint64_t elapsed=0;if(!post(c,"/device/request",std::move(json),202,body,elapsed)||body.body.size()>128)return false;
    auto doc=wisp::from_json(body.body,2);
    if(!doc||doc.value().type()!=wisp::Value::Type::Map||doc.value().as_map().size()!=2)return false;
    const auto* state=doc.value().find("state"),*rid=doc.value().find("request_id");
    if(!state||!rid||state->type()!=wisp::Value::Type::String||state->as_string()!="pending"||rid->type()!=wisp::Value::Type::String)return false;
    std::array<uint8_t,16> b{};if(!hex(rid->as_string(),b))return false;
    request_id=rid->as_string();return true;
}
bool read_test_dashboard(const TestRead& c,std::string& output,uint64_t& sequence){
    output.clear();sequence=0;std::string json;
    if(!form(c,false,json))return false;
    Buffer body;uint64_t elapsed=0;
    if(!post(c,"/device/read",std::move(json),200,body,elapsed))return false;
    std::vector<uint8_t> plain(MaxPlain);Opened openResult;
    bool ok=open(body.body,c.box,c.status,c.utc_ms+elapsed,c.last,psa_decipher,plain,openResult);
    if(ok){output.assign(reinterpret_cast<const char*>(plain.data()),openResult.length);sequence=openResult.sequence;}
    wipe(plain);return ok;
}
}
