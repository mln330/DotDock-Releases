#pragma once
#include "esp-native-audio-crypto.hpp"
#include "durable-esp-http.hpp"
namespace ddprod {
inline bool audioProof(const Link& l,const NativeAudioContext& c,std::string_view op,uint64_t ts,std::string_view extra,std::string& json,std::string& nonce,bool leaveOpen=false){
 json.clear();nonce.clear();if(!validAudioContext(c,ts,op=="cancel")||c.box!=tohex(l.box)||c.owner!=tohex(l.owner))return false;
 Nonce n{};Key proof{};if(psa_crypto_init()!=PSA_SUCCESS||psa_generate_random(n.data(),n.size())!=PSA_SUCCESS||!nonzero(n))return false;nonce=tohex(n);
 if(!ddmail::psa_hmac(l.reader,audioProofText(op,c,ts,nonce,extra),proof)){wipe(proof);return false;}
 json="{\"box\":\""+c.box+"\",\"request_id\":\""+c.request+"\",\"ts\":"+std::to_string(ts)+",\"nonce\":\""+nonce+"\",\"proof\":\""+tohex(proof)+"\""+(leaveOpen?"":"}");wipe(proof);return true;
}
}
