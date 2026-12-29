#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

// USB physical bench only. Byte framing has no network or credential semantics.
namespace ddusb {
constexpr size_t MaxPayload=6144,MaxHeader=128,MaxIds=8;
constexpr uint64_t TimeoutMs=5000;
inline bool hex(std::string_view s,size_t n){if(s.size()!=n)return false;for(char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;return true;}
// Locally generated state transitions and authenticated paired replies are
// distinct from the untrusted USB bench. The wire parser never emits
// InternalView. Keep the raw USB/legacy hard cap unchanged.
enum class Kind{None,View,Cancel,Error,Wifi,WifiStatus,Mailbox,Pairing,InternalView};
struct Frame{Kind kind=Kind::None;std::string id,digest,payload;};
class Parser {
 enum class State{Header,Body,Terminator,Discard}; State state=State::Header;
 std::string header,id,digest,payload;size_t length=0;uint64_t started=0;bool active=false;const bool allow_wifi,allow_mailbox;Kind data_kind=Kind::View;
 void reset(){state=State::Header;header.clear();id.clear();digest.clear();for(volatile char& c:payload)c=0;payload.clear();length=0;data_kind=Kind::View;started=0;active=false;}
 Frame fail(bool discard){reset();if(discard)state=State::Discard;return{Kind::Error,{},{},{}};}
 static std::string_view word(std::string_view& s){const auto p=s.find(' ');auto w=s.substr(0,p);if(p==s.npos)s={};else s.remove_prefix(p+1);return w;}
 Frame finishHeader(){
  std::string_view rest=header; if(word(rest)!="DDUSB1")return fail(false);
  auto cmd=word(rest),rid=word(rest);if(!hex(rid,32))return fail(false);
  if(cmd=="CANCEL"&&rest.empty()){Frame f{Kind::Cancel,std::string(rid),{}, {}};reset();return f;}
  if(allow_wifi&&cmd=="WIFI_STATUS"&&rest.empty()){Frame f{Kind::WifiStatus,std::string(rid),{}, {}};reset();return f;}
  if(cmd!="VIEW"&&!(allow_wifi&&cmd=="WIFI")&&!(allow_mailbox&&(cmd=="MAILBOX"||cmd=="PAIRING")))return fail(false);
  data_kind=cmd=="WIFI"?Kind::Wifi:cmd=="MAILBOX"?Kind::Mailbox:cmd=="PAIRING"?Kind::Pairing:Kind::View;
  auto len=word(rest);if(len.empty()||len.size()>4||len.front()=='0'||!hex(rest,64))return fail(false);
  size_t n=0;for(char c:len){if(c<'0'||c>'9')return fail(false);n=n*10+(c-'0');}if(n==0||n>MaxPayload||(data_kind==Kind::Wifi&&n>191)||((data_kind==Kind::Mailbox||data_kind==Kind::Pairing)&&n>512))return fail(false);
  id=std::string(rid);digest=std::string(rest);length=n;payload.clear();payload.reserve(n);state=State::Body;return{};
 }
public:
 explicit Parser(bool wifi=false,bool mailbox=false):allow_wifi(wifi),allow_mailbox(mailbox){}
 Frame tick(uint64_t now){if(active&&(now<started||now-started>=TimeoutMs))return fail(true);return{};}
 Frame feed(uint8_t ch,uint64_t now){auto t=tick(now);if(t.kind==Kind::Error){if(ch=='\n')reset();return t;}
  if(state==State::Discard){if(ch=='\n')reset();return{};}
  if(!active){if(ch=='\n'||ch=='\r')return{};started=now;active=true;}
  if(state==State::Header){if(ch=='\n')return finishHeader();if(ch<32||ch>126||header.size()>=MaxHeader)return fail(true);header.push_back(static_cast<char>(ch));return{};}
  if(state==State::Body){if(ch==0)return fail(true);payload.push_back(static_cast<char>(ch));if(payload.size()==length)state=State::Terminator;return{};}
  if(ch!='\n')return fail(true);
  Frame f{data_kind,std::move(id),std::move(digest),std::move(payload)};reset();return f;
 }
};
// Bounded once-per-boot IDs. No eviction/reuse: after 8 submissions, reboot bench.
class Seen{
 std::array<std::string,MaxIds> ids{};size_t used=0;
public:
 bool reserve(std::string_view id){for(size_t i=0;i<used;i++)if(ids[i]==id)return false;if(used>=ids.size())return false;ids[used++]=id;return true;}
 bool admit(Kind kind,std::string_view id){
    if(!hex(id,32))return false;
    // InternalView must originate exclusively from the verified pair client
    // (one pending request, exact reply ID, increasing seq) or local fixed
    // state feedback after a checked pairing transition.
    return kind==Kind::InternalView||(kind==Kind::View&&reserve(id));
 }
};
}
