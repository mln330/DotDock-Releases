#pragma once
// Raw PCM is captured only after an explicit native gesture. This header
// serializes the exact protected gateway proof and WAV format, not a test UI.
#include "durable-native-client.hpp"
#include <cstring>
namespace ddprod {
inline constexpr size_t AudioMin=3244,AudioMax=320044;
inline void putU16(uint8_t* p,uint16_t x){p[0]=x;p[1]=x>>8;}
inline void putU32(uint8_t* p,uint32_t x){for(unsigned i=0;i<4;++i)p[i]=x>>(8*i);}
inline uint32_t getU32(const uint8_t* p){uint32_t x=0;for(unsigned i=0;i<4;++i)x|=uint32_t(p[i])<<(8*i);return x;}
inline uint16_t getU16(const uint8_t* p){return uint16_t(p[0])|(uint16_t(p[1])<<8);}
inline bool wavHeader(std::span<uint8_t> b){
 if(b.size()<AudioMin||b.size()>AudioMax||b.size()%2)return false;
 std::memcpy(b.data(),"RIFF",4);putU32(b.data()+4,b.size()-8);std::memcpy(b.data()+8,"WAVEfmt ",8);
 putU32(b.data()+16,16);putU16(b.data()+20,1);putU16(b.data()+22,1);putU32(b.data()+24,16000);putU32(b.data()+28,32000);putU16(b.data()+32,2);putU16(b.data()+34,16);std::memcpy(b.data()+36,"data",4);putU32(b.data()+40,b.size()-44);return true;
}
inline bool validWav(std::span<const uint8_t> b){
 if(b.size()<AudioMin||b.size()>AudioMax||b.size()%2)return false;
 return std::memcmp(b.data(),"RIFF",4)==0&&getU32(b.data()+4)==b.size()-8&&std::memcmp(b.data()+8,"WAVEfmt ",8)==0&&getU32(b.data()+16)==16&&getU16(b.data()+20)==1&&getU16(b.data()+22)==1&&getU32(b.data()+24)==16000&&getU32(b.data()+28)==32000&&getU16(b.data()+32)==2&&getU16(b.data()+34)==16&&std::memcmp(b.data()+36,"data",4)==0&&getU32(b.data()+40)==b.size()-44;
}
struct NativeAudioContext{std::string origin,owner,box,request;uint64_t expires=0;};
inline bool validAudioContext(const NativeAudioContext& c,uint64_t now,bool cancel=false){return siteOrigin(c.origin)&&hexid(c.box)&&hexid(c.request)&&c.owner.size()==64&&std::all_of(c.owner.begin(),c.owner.end(),[](char x){return(x>='a'&&x<='f')||(x>='0'&&x<='9');})&&now>=1600000000000ULL&&((c.expires>now&&c.expires-now<=300000)||(cancel&&c.expires<=now&&now-c.expires<30000));}
// Reply view/audio can expire sooner than the original voice grant.
inline bool withinReplyLease(uint64_t now,uint64_t expiry){return now>=1600000000000ULL&&now<expiry;}
inline std::string audioProofText(std::string_view op,const NativeAudioContext& c,uint64_t ts,std::string_view nonce,std::string_view extra={}){
 return "dotdock/native-audio/"+std::string(op)+"/v1\n"+c.origin+"\n"+c.owner+"\n"+c.box+"\n"+c.request+"\n"+std::to_string(c.expires)+"\n"+std::to_string(ts)+"\n"+std::string(nonce)+(extra.empty()?"":"\n"+std::string(extra));
}
enum class PlaybackStage { Invalid, Waiting, Unavailable };
inline PlaybackStage parsePlaybackStage(std::string_view body,std::string_view& proof){
 proof={};constexpr std::string_view prefix="{\"audio\":\"",mid="\",\"proof\":\"",tail="\"}";
 if(body.size()>120||!body.starts_with(prefix)||!body.ends_with(tail))return PlaybackStage::Invalid;
 body.remove_prefix(prefix.size());body.remove_suffix(tail.size());const auto cut=body.find(mid);
 if(cut==body.npos)return PlaybackStage::Invalid;
 const auto stage=body.substr(0,cut);proof=body.substr(cut+mid.size());
 if(proof.size()!=64||!std::all_of(proof.begin(),proof.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');})){proof={};return PlaybackStage::Invalid;}
 return stage=="waiting"?PlaybackStage::Waiting:stage=="unavailable"?PlaybackStage::Unavailable:PlaybackStage::Invalid;
}
inline std::string playbackAad(const NativeAudioContext& c,std::string_view nonce,size_t len){return "dotdock/native-audio/playback/v1\n"+c.origin+"\n"+c.owner+"\n"+c.box+"\n"+c.request+"\n"+std::to_string(c.expires)+"\n"+std::string(nonce)+"\n"+std::to_string(len);}
}
