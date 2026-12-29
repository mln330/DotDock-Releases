#pragma once
#include "native-adapter.hpp"
#include "native-enrollment.hpp"
#include "durable-esp-http.hpp"
#include "durable-nvs.hpp"
#include <memory>
namespace ddprod {
Decoder espNativeDecoder();
inline Crypto espCrypto(){
 return Crypto{
  .hmac=[](std::span<const uint8_t,32> key,std::string_view msg,Key& tag){return ddmail::psa_hmac(key,msg,tag);},
  .random=[](Nonce& n){return psa_crypto_init()==PSA_SUCCESS&&psa_generate_random(n.data(),n.size())==PSA_SUCCESS&&nonzero(n);},
  .digest=[](std::string_view s,Key& out){size_t n=0;return psa_crypto_init()==PSA_SUCCESS&&psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(s.data()),s.size(),out.data(),out.size(),&n)==PSA_SUCCESS&&n==out.size();}
 };
}
// Clock provider must be tied to verified network time, never the bench UART.
using TrustedTime=std::function<uint64_t()>;
inline Transport espTransport(TrustedTime syncedNow,std::shared_ptr<EspHttpsSession> session=std::make_shared<EspHttpsSession>()){
 return [syncedNow=std::move(syncedNow),session=std::move(session)](std::string_view origin,std::string_view route,std::string_view json,size_t cap){
  const uint64_t before=syncedNow?syncedNow():0;
  if(before<1600000000000ULL){session->reset();return Reply{};}
  auto result=session->post(origin,route,json,cap,true);
  const uint64_t after=syncedNow();if(after<before||after-before>15000){session->reset();return Reply{};}
  result.receivedAt=after;return result;
 };
}
}
