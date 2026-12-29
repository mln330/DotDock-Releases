#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
namespace wisp::shell {
// Public QR only. Compact 88 bytes: version, public ID, P-256 public key,
// big-endian UTC expiry. No credential, code or private material.
inline bool pairing_qa_origin(std::string_view origin){
    const auto host=origin.starts_with("https://")?origin.substr(8):std::string_view{};
    bool sane=host.ends_with(".chatgpt.site")&&host.size()>13&&origin.size()<=160&&host.front()!='-'&&host.front()!='.'&&host.find("..")==host.npos&&host.find(".-")==host.npos&&host.find("-.")==host.npos;
    for(char c:host)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='.'))sane=false;
    size_t start=0;while(start<host.size()){const auto end=host.find('.',start);const auto part=host.substr(start,end==host.npos?host.size()-start:end-start);if(part.empty()||part.size()>63||part.front()=='-'||part.back()=='-')return false;if(end==host.npos)break;start=end+1;}
    return sane;
}
inline std::string pairing_qa_qr(std::string_view origin,std::string_view id,std::string_view public_key,uint64_t expires){
    auto valid=[](std::string_view h,size_t n){if(h.size()!=n)return false;for(char c:h)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;return true;};
    if(!pairing_qa_origin(origin)||!valid(id,32)||!valid(public_key,130)||!public_key.starts_with("04")||expires<1600000000000ULL||expires>281474976710655ULL)return {};
    std::array<uint8_t,88> bytes{};bytes[0]=1;
    auto decode=[&](std::string_view h,size_t at){auto nibble=[](char c){return c<='9'?c-'0':c-'a'+10;};for(size_t i=0;i<h.size();i+=2)bytes[at+i/2]=uint8_t(nibble(h[i])*16+nibble(h[i+1]));};
    decode(id,1);decode(public_key,17);
    for(int i=87;i>=82;--i){bytes[i]=uint8_t(expires&255);expires>>=8;}
    constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string b64;unsigned accumulator=0,bits=0;
    for(auto b:bytes){accumulator=(accumulator<<8)|b;bits+=8;while(bits>=6){bits-=6;b64+=alphabet[(accumulator>>bits)&63];}}
    if(bits)b64+=alphabet[(accumulator<<(6-bits))&63];
    return b64.size()==118?std::string(origin)+"/pair#dd1="+b64:std::string{};
}
}
