// Host-only exact wire interoperability. No sockets or real provider data.
#include "native-event-job.hpp"
#include <openssl/hmac.h>
#include <iostream>
namespace ddmail {
bool psa_hmac(std::span<const uint8_t,32> k,std::string_view text,std::array<uint8_t,32>& out){unsigned n=0;return HMAC(EVP_sha256(),k.data(),k.size(),reinterpret_cast<const unsigned char*>(text.data()),text.size(),out.data(),&n)&&n==out.size();}
}
int main(){
 using namespace ddmail;
 std::string raw,config;std::getline(std::cin,raw);Key key{};key.fill(0xdd);CallbackJob j;uint64_t now=1800000000000ULL;
 std::string owner(64,'b'),scope(32,'a'),box(32,'c');
 if(std::getline(std::cin,config)&&!config.empty()){
  auto v=wisp::from_json(config,2);if(!v||v.value().type()!=wisp::Value::Type::Map||v.value().as_map().size()!=5)return 2;
  auto* o=v.value().find("owner"),*s=v.value().find("scope"),*b=v.value().find("box"),*k=v.value().find("key"),*t=v.value().find("now");
  if(!o||!s||!b||!k||!t||o->type()!=wisp::Value::Type::String||s->type()!=wisp::Value::Type::String||b->type()!=wisp::Value::Type::String||k->type()!=wisp::Value::Type::String||!hex(k->as_string(),key)||!integer(*t,now))return 2;
  owner=o->as_string();scope=s->as_string();box=b->as_string();
 }
 if(!parse_callback_job(raw,key,owner,scope,box,now,j)){std::cout<<"REJECT\n";return 0;}
 // Synthetic echo is only for fixture cross-language receipt validation. It
 // absolutely cannot be treated as platform/TLS proof.
 auto v=wisp::from_json(std::string_view(reinterpret_cast<char*>(j.body.data()),j.body.size()),6);
 const auto* challenge=v.value().find("challenge");
 const auto response=challenge?wisp::to_json(wisp::Value(wisp::Map{{"challenge",*challenge}})):std::string("{}");
 std::string receipt;
 if(!make_callback_receipt(j,key,200,"application/json",std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(response.data()),response.size()),now+200,receipt))return 2;
 std::cout<<receipt<<"\n";j.clear();return 0;
}
