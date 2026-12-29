#include "native-event-job.hpp"
#include <algorithm>
#include <memory>
#include <new>
namespace ddmail {
namespace {
using V=wisp::Value;
constexpr char B64[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
bool lowerhex(std::string_view s,size_t n){return s.size()==n&&std::all_of(s.begin(),s.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');});}
const V* member(const V& v,std::string_view k){return v.type()==V::Type::Map?v.find(k):nullptr;}
bool exact(const V& v,std::initializer_list<std::string_view> keys){return v.type()==V::Type::Map&&v.as_map().size()==keys.size()&&std::all_of(keys.begin(),keys.end(),[&](auto k){return member(v,k)!=nullptr;});}
std::string_view str(const V& v,std::string_view k){auto* p=member(v,k);return p&&p->type()==V::Type::String?std::string_view(p->as_string()):std::string_view{};}
bool num(const V& v,std::string_view k,uint64_t& out){auto* p=member(v,k);return p&&integer(*p,out);}
bool decode64(std::string_view s,std::vector<uint8_t>& out){
 out.clear();if(s.empty()||s.size()>4*((DD_BODY_CAP+2)/3)||s.size()%4)return false;
 auto d=[](char c)->int{auto it=std::find(B64,B64+64,c);return it==B64+64?-1:int(it-B64);};
 for(size_t i=0;i<s.size();i+=4){
  int a=d(s[i]),b=d(s[i+1]),c=s[i+2]=='='?-2:d(s[i+2]),e=s[i+3]=='='?-2:d(s[i+3]);
  if(a<0||b<0||c==-1||e==-1||(c==-2&&(e!=-2||(b&15)))||(e==-2&&c>=0&&(c&3))||((c==-2||e==-2)&&i+4!=s.size()))return false;
  out.push_back(uint8_t(a<<2|b>>4));if(c>=0){out.push_back(uint8_t(b<<4|c>>2));if(e>=0)out.push_back(uint8_t(c<<6|e));}
 }return out.size()<=DD_BODY_CAP;
}
std::string encode64(std::span<const uint8_t> in){std::string s;s.reserve(4*((in.size()+2)/3));for(size_t i=0;i<in.size();i+=3){unsigned a=in[i],b=i+1<in.size()?in[i+1]:0,c=i+2<in.size()?in[i+2]:0;s+=B64[a>>2];s+=B64[(a&3)<<4|b>>4];s+=i+1<in.size()?B64[(b&15)<<2|c>>6]:'=';s+=i+2<in.size()?B64[c&63]:'=';}return s;}
std::string hx(std::span<const uint8_t> a){std::string s;const char* h="0123456789abcdef";s.reserve(a.size()*2);for(auto v:a){s+=h[v>>4];s+=h[v&15];}return s;}
bool tag(const Key& key,std::string_view domain,std::string_view raw,std::string& out){Key m{};std::string msg(domain);msg+='\0';msg+=raw;bool ok=psa_hmac(key,msg,m);if(ok)out=hx(m);wipe(m);for(volatile char& c:msg)c=0;return ok;}
bool match(std::string_view a,std::string_view b){if(a.size()!=b.size())return false;unsigned char diff=0;for(size_t i=0;i<a.size();++i)diff|=a[i]^b[i];return diff==0;}
bool validpath(std::string_view p){return p.size()>=2&&p.size()<=1024&&p[0]=='/'&&p[1]!='/'&&std::all_of(p.begin(),p.end(),[](char c){return c>=33&&c<=126&&c!='#'&&c!='\\';});}
bool dec(std::string_view s,uint64_t& n){if(s.empty()||s.size()>10)return false;n=0;for(char c:s){if(c<'0'||c>'9')return false;n=n*10+c-'0';}return s==std::to_string(n);}
}
void CallbackJob::clear(){wipe(body);body.clear();for(auto* p:{&owner,&scope,&box,&id,&nonce,&path,&webhookId,&ts,&signature,&subscription}){for(volatile char& c:*p)c=0;p->clear();}expires=0;}
dd_signed_request CallbackJob::request() const{return {CallbackHost.data(),CallbackHost.data(),path.c_str(),path.c_str(),webhookId.c_str(),ts.c_str(),signature.c_str(),subscription.c_str(),body.data(),body.size()};}
bool parse_callback_job(std::string_view envelope,const Key& key,std::string_view owner,std::string_view scope,std::string_view box,uint64_t now,CallbackJob& out){
 out.clear();if(envelope.empty()||envelope.size()>8192||now<1600000000000ULL||now>MaxExact-10000||!lowerhex(owner,64)||!lowerhex(scope,32)||!lowerhex(box,32)||envelope.find('\0')!=envelope.npos)return false;
 auto ev=wisp::from_json(envelope,3);if(!ev||!exact(ev.value(),{"raw","tag"}))return false;
 auto raw=str(ev.value(),"raw"),proof=str(ev.value(),"tag");std::string expected;if(raw.empty()||raw.size()>4096||!lowerhex(proof,64)||!tag(key,"dd-paired-job-v1",raw,expected)||!match(proof,expected))return false;
 auto doc=wisp::from_json(raw,5);if(!doc)return false;const auto& v=doc.value();uint64_t ver=0,ex=0;
 if(!exact(v,{"version","owner","scope","box","id","nonce","expires","url","headers","bodyB64"})||!num(v,"version",ver)||ver!=1||str(v,"owner")!=owner||str(v,"scope")!=scope||str(v,"box")!=box||!lowerhex(str(v,"id"),32)||!lowerhex(str(v,"nonce"),32)||!num(v,"expires",ex)||ex<=now||ex>now+10000)return false;
 constexpr std::string_view prefix="https://connectors.api.openai.com";auto url=str(v,"url");
 if(!url.starts_with(prefix)||!validpath(url.substr(prefix.size())))return false;
 auto* h=member(v,"headers");if(!h||!exact(*h,{"Content-Type","Content-Length","webhook-id","webhook-timestamp","webhook-signature","X-MCP-Subscription-Id"})||str(*h,"Content-Type")!="application/json")return false;
 uint64_t len=0,ts=0;if(!dec(str(*h,"Content-Length"),len)||!dec(str(*h,"webhook-timestamp"),ts)||ts+30<now/1000||ts>now/1000+30)return false;
 CallbackJob candidate;candidate.owner=owner;candidate.scope=scope;candidate.box=box;candidate.id=str(v,"id");candidate.nonce=str(v,"nonce");candidate.path=url.substr(prefix.size());candidate.webhookId=str(*h,"webhook-id");candidate.ts=str(*h,"webhook-timestamp");candidate.signature=str(*h,"webhook-signature");candidate.subscription=str(*h,"X-MCP-Subscription-Id");candidate.expires=ex;
 if(!decode64(str(v,"bodyB64"),candidate.body)||candidate.body.size()!=len){candidate.clear();return false;}
 const auto req=candidate.request();std::unique_ptr<char[]> header(new(std::nothrow) char[DD_HEADER_CAP+1]);size_t size=0;if(!header){candidate.clear();return false;}
 if(!dd_make_signed_post(header.get(),DD_HEADER_CAP+1,&size,req.host,req.trusted_host,req.path,req.trusted_path,req.body_length,req.id,req.timestamp,req.signature,req.subscription)){candidate.clear();return false;}
 auto bdoc=wisp::from_json(std::string_view(reinterpret_cast<const char*>(candidate.body.data()),candidate.body.size()),5);if(!bdoc){candidate.clear();return false;}
 const auto& b=bdoc.value();bool valid=false;
 if(candidate.webhookId.starts_with("msg_verification_"))valid=exact(b,{"type","challenge"})&&str(b,"type")=="verification"&&lowerhex(str(b,"challenge"),48);
 else if(candidate.webhookId.starts_with("evt_")){const auto* data=member(b,"data");const auto* cursor=member(b,"cursor");valid=exact(b,{"eventId","name","timestamp","data","cursor"})&&str(b,"eventId")==candidate.webhookId&&str(b,"name")=="dotdock.request_ready"&&str(b,"timestamp").size()==24&&data&&exact(*data,{"request_id","box"})&&lowerhex(str(*data,"request_id"),32)&&str(*data,"box")==box&&cursor&&cursor->type()==V::Type::Null;}
 if(!valid){candidate.clear();return false;}out=std::move(candidate);return true;
}
bool make_callback_receipt(const CallbackJob& j,const Key& key,unsigned status,std::string_view media,std::span<const uint8_t> body,uint64_t now,std::string& out){
 out.clear();if(j.expires<=now||status<200||status>=300||body.size()>DD_BODY_CAP||(!media.empty()&&media!="application/json"&&media!="application/json; charset=utf-8"))return false;
 const auto raw="{\"version\":1,\"owner\":\""+j.owner+"\",\"scope\":\""+j.scope+"\",\"box\":\""+j.box+"\",\"id\":\""+j.id+"\",\"nonce\":\""+j.nonce+"\",\"expires\":"+std::to_string(j.expires)+",\"status\":"+std::to_string(status)+",\"contentType\":\""+std::string(media)+"\",\"bodyB64\":\""+encode64(body)+"\"}";
 std::string proof;if(!tag(key,"dd-paired-receipt-v1",raw,proof))return false;
 out=wisp::to_json(V(wisp::Map{{"raw",V(raw)},{"tag",V(proof)}}));return true;
}
}
