#pragma once
#include "native-audio-wire.hpp"
#include "native-pairing.hpp"
#include "esp-sealed-store.hpp"
#include "esp_heap_caps.h"
#include "wisp/base/json.hpp"
namespace ddprod {
struct CaptureGrant{NativeAudioContext context;std::string scope,grant,recipient;};
struct SealedAudio{std::string epk,iv,digest;size_t length=0;std::vector<uint8_t> cipher;};
inline bool parseCaptureGrant(std::string_view raw,const NativeAudioContext& c,uint64_t now,CaptureGrant& out){
 out={};if(!validAudioContext(c,now))return false;auto p=wisp::from_json(raw,3);
 if(!p||p.value().type()!=wisp::Value::Type::Map||p.value().as_map().size()!=7)return false;
 auto str=[&](const char* name)->std::string{const auto* v=p.value().find(name);return v&&v->type()==wisp::Value::Type::String?v->as_string():std::string{};};
 auto ex=p.value().find("expires");std::array<uint8_t,65> recipient{};
 if(str("origin")!=c.origin||str("box")!=c.box||str("owner")!=c.owner||!ex||ex->type()!=wisp::Value::Type::Int||uint64_t(ex->as_int())!=c.expires)return false;
 auto scope=str("scope"),grant=str("grant"),peer=str("recipient");
 if(!hexid(scope)||!hexid(grant)||!ddmail::hex(peer,recipient)||recipient[0]!=4)return false;
 out={c,std::move(scope),std::move(grant),std::move(peer)};return true;
}
inline bool rawHkdf(const Key& shared,std::span<const uint8_t,16> salt,std::string_view info,Key& key){
 psa_key_derivation_operation_t op=PSA_KEY_DERIVATION_OPERATION_INIT;
 const bool ok=psa_key_derivation_setup(&op,PSA_ALG_HKDF(PSA_ALG_SHA_256))==PSA_SUCCESS&&psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_SALT,salt.data(),salt.size())==PSA_SUCCESS&&psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_SECRET,shared.data(),shared.size())==PSA_SUCCESS&&psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_INFO,reinterpret_cast<const uint8_t*>(info.data()),info.size())==PSA_SUCCESS&&psa_key_derivation_output_bytes(&op,key.data(),key.size())==PSA_SUCCESS;
 const auto rc=psa_key_derivation_abort(&op);if(!ok||rc!=PSA_SUCCESS){wipe(key);return false;}return true;
}
inline bool sealNativeAudio(const CaptureGrant& g,std::span<uint8_t> wav,uint64_t now,SealedAudio& out){
 out={};if(!validAudioContext(g.context,now)||!validWav(wav)||!hexid(g.scope)||!hexid(g.grant)||psa_crypto_init()!=PSA_SUCCESS){ddmail::wipe(wav);return false;}
 Key shared{},aes{},digest{};std::array<uint8_t,65> peer{},pub{};std::array<uint8_t,12> iv{};std::array<uint8_t,16> salt{};psa_key_id_t ecdh=0,h=0;size_t len=0;
 psa_key_attributes_t a=PSA_KEY_ATTRIBUTES_INIT;psa_set_key_type(&a,PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));psa_set_key_bits(&a,256);psa_set_key_usage_flags(&a,PSA_KEY_USAGE_DERIVE);psa_set_key_algorithm(&a,PSA_ALG_ECDH);
 bool ok=ddmail::hex(g.recipient,peer)&&peer[0]==4&&ddmail::hex(g.grant,salt)&&psa_generate_key(&a,&ecdh)==PSA_SUCCESS;
 psa_reset_key_attributes(&a);
 ok=ok&&psa_export_public_key(ecdh,pub.data(),pub.size(),&len)==PSA_SUCCESS&&len==pub.size()&&psa_raw_key_agreement(PSA_ALG_ECDH,ecdh,peer.data(),peer.size(),shared.data(),shared.size(),&len)==PSA_SUCCESS&&len==shared.size();
 if(ecdh)psa_destroy_key(ecdh);
 const auto& c=g.context;const auto ctx=c.origin+"\n"+g.scope+"\n"+c.owner+"\n"+c.box+"\n"+g.grant+"\n"+std::to_string(c.expires);
 ok=ok&&rawHkdf(shared,salt,"dotdock/phone-raw/v1\n"+ctx,aes)&&psa_generate_random(iv.data(),iv.size())==PSA_SUCCESS&&psaAeadKey(aes,PSA_KEY_USAGE_ENCRYPT,h);
 wipe(shared);wipe(aes);
 if(ok&&heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)<wav.size()+16+4096)ok=false;
 if(ok){
  out.epk=tohex(pub);out.iv=tohex(iv);out.length=wav.size();out.cipher.resize(wav.size()+16);
  const auto aad="dotdock/phone-raw/v1\n"+ctx+"\n"+out.epk+"\n"+out.iv+"\n"+std::to_string(out.length);
  ok=psa_aead_encrypt(h,PSA_ALG_GCM,iv.data(),iv.size(),reinterpret_cast<const uint8_t*>(aad.data()),aad.size(),wav.data(),wav.size(),out.cipher.data(),out.cipher.size(),&len)==PSA_SUCCESS&&len==out.cipher.size()&&psa_hash_compute(PSA_ALG_SHA_256,out.cipher.data(),out.cipher.size(),digest.data(),digest.size(),&len)==PSA_SUCCESS&&len==digest.size();
  if(ok)out.digest=tohex(digest);
 }
 if(h){psa_destroy_key(h);}
 wipe(digest);ddmail::wipe(wav);
 if(!ok){ddmail::wipe(out.cipher);out={};}return ok;
}
inline bool openNativePlayback(const NativeAudioContext& c,const Key& status,std::string_view nonce,std::span<const uint8_t> wire,uint64_t now,std::vector<uint8_t>& plain){
 ddmail::wipe(plain);plain.clear();if(!validAudioContext(c,now)||!hexid(nonce)||wire.size()<AudioMin+28||wire.size()>AudioMax+28)return false;
 const size_t n=wire.size()-28;if(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)<n+4096)return false;plain.resize(n);const auto aad=playbackAad(c,nonce,n);psa_key_id_t h=0;size_t len=0;
 const bool ok=psaAeadKey(status,PSA_KEY_USAGE_DECRYPT,h)&&psa_aead_decrypt(h,PSA_ALG_GCM,wire.data(),12,reinterpret_cast<const uint8_t*>(aad.data()),aad.size(),wire.data()+12,wire.size()-12,plain.data(),plain.size(),&len)==PSA_SUCCESS&&len==n&&validWav(plain);
 if(h){psa_destroy_key(h);}
 if(!ok){ddmail::wipe(plain);plain.clear();}return ok;
}
}
