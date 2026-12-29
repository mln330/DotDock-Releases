#pragma once
// Optional read-only idle transport using the existing trusted paired link.
// Independent proof and HKDF domains; no event, voice or alternate host.
#include "durable-native-client.hpp"
#include "../native-envelope.hpp"
#include <vector>
namespace ddprod {
constexpr uint64_t IdleReadInterval=600000,IdleMaxBackoff=3600000;
constexpr size_t IdleMaxPlain=4096,IdleMaxWire=9000,IdleMaxReply=9200;
enum class IdleReadStatus { NotAttempted, Transient, Empty, Denied, Invalid, Accepted };
struct IdleSnapshot {
 uint64_t issued=0,expires=0,seq=0;
 std::string plaintext;
 IdleSnapshot()=default;IdleSnapshot(const IdleSnapshot&)=delete;IdleSnapshot& operator=(const IdleSnapshot&)=delete;
 void clear(){for(volatile char& c:plaintext)c=0;plaintext.clear();issued=expires=seq=0;}
 ~IdleSnapshot(){clear();}
};
struct IdleCadence {
 uint64_t next=0;unsigned failures=0;
 bool due(uint64_t mono)const{return mono>=next;}
 void attempted(uint64_t mono){next=mono+IdleReadInterval;}
 void completed(uint64_t mono,IdleReadStatus status){
  if(status==IdleReadStatus::Accepted||status==IdleReadStatus::Empty){failures=0;return;}
  if(status==IdleReadStatus::NotAttempted)return;
  failures=std::min(failures+1,4u);
  next=std::max(next,mono+std::min(IdleMaxBackoff,IdleReadInterval*(uint64_t(1)<<(failures-1))));
 }
};
inline bool idleEqual(std::string_view a,std::string_view b){
 if(a.size()!=b.size()){return false;}
 unsigned d=0;for(size_t i=0;i<a.size();++i)d|=unsigned(a[i]^b[i]);return d==0;
}
inline bool idleHkdf(const Crypto& crypto,const Key& status,Key& out){
 // RFC5869 HKDF-SHA256, empty salt is HashLen zero bytes. Exactly 32-byte
 // output, single expansion block. Existing PSA HMAC avoids a new primitive.
 Key zero{},prk{};constexpr char info[]="dotdock/idle/v1\x01";
 const bool ok=crypto.hmac&&crypto.hmac(zero,std::string_view(reinterpret_cast<const char*>(status.data()),status.size()),prk)&&crypto.hmac(prk,std::string_view(info,sizeof(info)-1),out);
 wipe(zero);wipe(prk);if(!ok)wipe(out);return ok;
}
inline bool idleTime(uint64_t t){return t>=1577836800000ULL&&t<4102444800000ULL;}
inline IdleReadStatus DurableDeviceClient::pollIdle(uint64_t now,IdleDecipher decipher,const IdleValidate& validate,IdleSnapshot& result){
 result.clear();const auto* l=check(now);
 if(!l||(!request_.empty()&&now<requestExpires_)||!decipher||!validate||!idleTime(now))return IdleReadStatus::NotAttempted;
 Nonce n{};if(!getNonce(n))return IdleReadStatus::Invalid;
 const auto box=tohex(l->box),owner=tohex(l->owner),ns=tohex(n),ts=std::to_string(now),floor=std::to_string(l->last);
 std::string proof;if(!signedProof(*l,"dotdock/idle/read/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+ts+"\n"+ns+"\n"+floor,proof))return IdleReadStatus::Invalid;
 const auto body="{\"box\":\""+box+"\",\"ts\":"+ts+",\"nonce\":\""+ns+"\",\"last\":"+floor+",\"proof\":\""+proof+"\"}";
 auto r=transport_(origin_,"/durable/device/idle/read",body,IdleMaxReply);
 for(volatile char& c:proof)c=0;
 if(!r.receivedAt||r.receivedAt<now||r.receivedAt-now>15000||!idleTime(r.receivedAt))return IdleReadStatus::Invalid;
 now=r.receivedAt;
 if(r.status==0||r.status==429||r.status>=500)return IdleReadStatus::Transient;
 if(r.status==403||r.status==401)return IdleReadStatus::Denied;
 if(r.status==404&&r.body=="{\"state\":\"empty\"}")return IdleReadStatus::Empty;
 if(r.status!=200||r.body.empty()||r.body.size()>IdleMaxReply)return IdleReadStatus::Invalid;
 auto outer=wisp::from_json(r.body,2);
 if(!outer||outer.value().type()!=wisp::Value::Type::Map||outer.value().as_map().size()!=2)return IdleReadStatus::Invalid;
 const auto* w=outer.value().find("wire");const auto* p=outer.value().find("proof");
 if(!w||!p||w->type()!=wisp::Value::Type::String||p->type()!=wisp::Value::Type::String||p->as_string().size()!=64)return IdleReadStatus::Invalid;
 const auto& wire=w->as_string();if(wire.empty()||wire.size()>IdleMaxWire||wire.find('\0')!=wire.npos)return IdleReadStatus::Invalid;
 auto parsed=wisp::from_json(wire,2);
 if(!parsed||parsed.value().type()!=wisp::Value::Type::List||parsed.value().as_list().size()!=12)return IdleReadStatus::Invalid;
 const auto& a=parsed.value().as_list();
 for(size_t i:{0u,1u,2u,3u,5u,9u,10u,11u})if(a[i].type()!=wisp::Value::Type::String)return IdleReadStatus::Invalid;
 uint64_t revision=0,seq=0,issued=0,expires=0;
 if(a[0].as_string()!="dotdock/idle/v1"||a[1].as_string()!=origin_||a[2].as_string()!=owner||a[3].as_string()!=box||
    !ddmail::integer(a[4],revision)||revision<3||!hexid(a[5].as_string())||
    !ddmail::integer(a[6],seq)||!seq||seq<=l->last||!ddmail::integer(a[7],issued)||!ddmail::integer(a[8],expires)||
    !idleTime(issued)||!idleTime(expires)||issued>now||expires<=now||expires<=issued||expires-issued>7200000)return IdleReadStatus::Invalid;
 const auto& ivHex=a[9].as_string();const auto& cipherHex=a[10].as_string();const auto& tagHex=a[11].as_string();
 if(cipherHex.empty()||cipherHex.size()%2||cipherHex.size()/2>IdleMaxPlain)return IdleReadStatus::Invalid;
 const auto aad="[\"dotdock/idle/v1\",\""+origin_+"\",\""+owner+"\",\""+box+"\","+std::to_string(revision)+",\""+a[5].as_string()+"\","+std::to_string(seq)+","+std::to_string(issued)+","+std::to_string(expires)+"]";
 // All strings are exact paired identity or lower hex. Canonical wire
 // avoids alternate encodings of the same metadata; receipt hashes exact bytes.
 if(wire!=aad.substr(0,aad.size()-1)+",\""+ivHex+"\",\""+cipherHex+"\",\""+tagHex+"\"]")return IdleReadStatus::Invalid;
 Key digest{};if(!crypto_.digest||!crypto_.digest(wire,digest)){wipe(digest);return IdleReadStatus::Invalid;}
 std::string expected;const bool receipt=signedProof(*l,"dotdock/idle/read-receipt/v1\n"+origin_+"\n"+owner+"\n"+box+"\n"+ns+"\n"+std::to_string(seq)+"\n"+tohex(digest),expected)&&idleEqual(expected,p->as_string());
 wipe(digest);for(volatile char& c:expected)c=0;if(!receipt)return IdleReadStatus::Invalid;
 std::array<uint8_t,12> iv{};std::array<uint8_t,16> tag{};std::vector<uint8_t> cipher(cipherHex.size()/2),plain(cipher.size());Key aes{};
 const bool fields=ddmail::hex(ivHex,iv)&&ddmail::hex(cipherHex,cipher)&&ddmail::hex(tagHex,tag)&&idleHkdf(crypto_,l->status,aes);
 size_t length=0;bool ok=fields&&decipher(aes,iv,aad,cipher,tag,plain,length)&&length==cipher.size()&&length>0;
 wipe(aes);ddmail::wipe(cipher);
 if(ok)ok=validate(std::string_view(reinterpret_cast<const char*>(plain.data()),length),issued,expires,now);
 // No user-visible plaintext before exact schema AND durable sequence commit.
 if(ok)ok=link_.commitSequence(seq);
 if(ok){result.issued=issued;result.expires=expires;result.seq=seq;result.plaintext.assign(reinterpret_cast<const char*>(plain.data()),length);}
 ddmail::wipe(plain);
 return ok?IdleReadStatus::Accepted:IdleReadStatus::Invalid;
}
}
