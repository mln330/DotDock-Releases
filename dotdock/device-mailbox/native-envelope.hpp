#pragma once
// Ordered compact JSON wire envelope, opposite of opaque-status.mjs::envelopeWire.
// Caller supplies independently trusted UTC and boot-persistent sequence for production.
#include "wisp/base/json.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace ddmail {
constexpr size_t MaxPlain=6800,MaxWire=14000;
constexpr uint64_t MaxTtl=9000000,MaxClockSkew=30000,MaxExact=9007199254740991ULL;
using Key=std::array<uint8_t,32>;
using Decipher=bool(*)(std::span<const uint8_t,32>,std::span<const uint8_t,12>,
                      std::string_view,std::span<const uint8_t>,std::span<const uint8_t,16>,
                      std::span<uint8_t>,size_t&);
inline void wipe(std::span<uint8_t> a){for(volatile uint8_t& b:a)b=0;}
inline bool hex(std::string_view s,std::span<uint8_t> out){
    if(s.size()!=out.size()*2)return false;
    auto digit=[](char c){return c>='0'&&c<='9'?int(c-'0'):c>='a'&&c<='f'?int(c-'a'+10):-1;};
    for(size_t i=0;i<out.size();++i){int a=digit(s[i*2]),b=digit(s[i*2+1]);if(a<0||b<0)return false;out[i]=uint8_t(a*16+b);}
    return true;
}
inline bool integer(const wisp::Value& v,uint64_t& out){
    if(v.type()!=wisp::Value::Type::Int||v.as_int()<0||uint64_t(v.as_int())>MaxExact)return false;
    out=uint64_t(v.as_int());return true;
}
struct Opened{uint64_t sequence=0,issued=0,expires=0;size_t length=0;};
inline bool open(std::string_view wire,std::string_view box,const Key& key,uint64_t now,uint64_t last,
                 Decipher decrypt,std::span<uint8_t> output,Opened& result){
    result={};wipe(output);
    // Require plausible trusted wall clock, no unchecked overflow, exact wire boundaries.
    if(!decrypt||wire.empty()||wire.size()>MaxWire||now<1600000000000ULL||now>MaxExact-MaxClockSkew||box.size()!=32||wire.find('\0')!=std::string_view::npos)return false;
    std::array<uint8_t,16> boxbytes{};
    if(!hex(box,boxbytes))return false;
    auto doc=wisp::from_json(wire,2);
    if(!doc||doc.value().type()!=wisp::Value::Type::List)return false;
    const auto& a=doc.value().as_list();
    if(a.size()!=8||a[1].type()!=wisp::Value::Type::String||a[1].as_string()!=box)return false;
    uint64_t version=0,seq=0,issued=0,expires=0;
    if(!integer(a[0],version)||version!=1||!integer(a[2],seq)||seq==0||seq<=last||
       !integer(a[3],issued)||!integer(a[4],expires)||issued>now+MaxClockSkew||
       expires<=now||expires<=issued||expires-issued>MaxTtl)return false;
    for(size_t i=5;i<8;++i)if(a[i].type()!=wisp::Value::Type::String)return false;
    const auto& c=a[6].as_string();
    if(c.empty()||c.size()%2||c.size()/2>MaxPlain||c.size()/2>output.size())return false;
    std::array<uint8_t,12> iv{};std::array<uint8_t,16> tag{};
    std::vector<uint8_t> cipher(c.size()/2);
    if(!hex(a[5].as_string(),iv)||!hex(c,cipher)||!hex(a[7].as_string(),tag)){wipe(cipher);return false;}
    const std::string aad="[1,\""+std::string(box)+"\","+std::to_string(seq)+","+std::to_string(issued)+","+std::to_string(expires)+"]";
    size_t bytes=0;
    bool ok=decrypt(key,iv,aad,cipher,tag,output,bytes)&&bytes==cipher.size()&&bytes>0;
    wipe(cipher);
    if(!ok){wipe(output);return false;}
    result={seq,issued,expires,bytes};return true;
}
}
