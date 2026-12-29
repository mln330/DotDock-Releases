#pragma once
#include "native-frame.hpp"
#include "native-esp-adapter.hpp"
#include "psa/crypto.h"
#include "esp_heap_caps.h"
namespace ddprod {
// AEAD is incremental: each LVGL band is compressed and encrypted immediately.
// Only bounded ciphertext is retained for an asynchronous network task.
class EspFrameSealer {
 psa_aead_operation_t op_=PSA_AEAD_OPERATION_INIT;psa_key_id_t key_=0;bool live_=false;
 std::vector<uint8_t> cipher_;std::array<uint8_t,16> pending_{};size_t pending_size_=0,plain_size_=0;
 bool encryptChunk(std::span<const uint8_t> plain){
  if(plain.empty())return true;
  std::vector<uint8_t> buffer(plain.size()+16);size_t n=0;const auto r=psa_aead_update(&op_,plain.data(),plain.size(),buffer.data(),buffer.size(),&n);
  if(r!=PSA_SUCCESS||n>FrameMax-cipher_.size()){printf("DD mirror sealer append rejected psa=%ld bytes=%u\n",(long)r,(unsigned)cipher_.size());wipe(buffer);abort();return false;}cipher_.insert(cipher_.end(),buffer.begin(),buffer.begin()+n);wipe(buffer);return true;
 }
 public:
 EspFrameSealer()=default;EspFrameSealer(const EspFrameSealer&)=delete;~EspFrameSealer(){abort();}
 void abort(){psa_aead_abort(&op_);if(key_)psa_destroy_key(key_);key_=0;live_=false;wipe(cipher_);cipher_.clear();wipe(pending_);pending_size_=plain_size_=0;}
 bool begin(const Key& status,std::string_view origin,std::string_view owner,std::string_view box,std::string_view frame,std::span<const uint8_t,12> iv,uint64_t seq,uint64_t issued,uint64_t expires){
  abort();if(!hexid(frame)||!hexid(box)||owner.size()!=64||expires<=issued||expires-issued>120000)return false;
  Key derived{};if(!ddmail::psa_hmac(status,frameKeyText(origin,owner,box,frame),derived)){wipe(derived);return false;}
  psa_key_attributes_t a=PSA_KEY_ATTRIBUTES_INIT;psa_set_key_type(&a,PSA_KEY_TYPE_AES);psa_set_key_bits(&a,256);psa_set_key_usage_flags(&a,PSA_KEY_USAGE_ENCRYPT);psa_set_key_algorithm(&a,PSA_ALG_GCM);
  const auto imported=psa_import_key(&a,derived.data(),derived.size(),&key_);psa_reset_key_attributes(&a);wipe(derived);if(imported!=PSA_SUCCESS){abort();return false;}
  const auto aad=frameAad(origin,owner,box,frame,seq,issued,expires);
  live_=psa_aead_encrypt_setup(&op_,key_,PSA_ALG_GCM)==PSA_SUCCESS&&psa_aead_set_nonce(&op_,iv.data(),iv.size())==PSA_SUCCESS&&psa_aead_update_ad(&op_,reinterpret_cast<const uint8_t*>(aad.data()),aad.size())==PSA_SUCCESS;
  if(!live_||heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<FrameMax+16){printf("DD mirror sealer start rejected live=%d largest=%u\n",int(live_),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));abort();return false;}
  try{cipher_.reserve(FrameMax+16);}catch(...){abort();return false;}return true;
 }
 bool append(std::span<const uint8_t> plain){
  if(!live_||plain.empty()||plain.size()>FrameBandBytes||plain_size_>FrameMax||plain.size()>FrameMax-plain_size_){abort();return false;}
  plain_size_+=plain.size();
  // ESP-IDF's hardware GCM update starts each call at a block boundary.
  // Stream exact 16-byte multiples; only the final update may be partial.
  if(pending_size_){const size_t n=std::min(16-pending_size_,plain.size());std::copy_n(plain.data(),n,pending_.data()+pending_size_);pending_size_+=n;plain=plain.subspan(n);
   if(pending_size_==16){if(!encryptChunk(pending_))return false;wipe(pending_);pending_size_=0;}}
  const size_t aligned=plain.size()&~size_t(15);if(aligned&&!encryptChunk(plain.first(aligned)))return false;
  plain=plain.subspan(aligned);if(!plain.empty()){std::copy(plain.begin(),plain.end(),pending_.begin());pending_size_=plain.size();}return true;
 }
 bool finish(const NativeFrameCapture& capture,std::vector<uint8_t>& out){
  wipe(out);out.clear();if(!live_||!capture.complete()||plain_size_!=capture.size()){abort();return false;}
  if(pending_size_&&!encryptChunk(std::span<const uint8_t>(pending_.data(),pending_size_))){return false;}
  wipe(pending_);pending_size_=0;
  std::array<uint8_t,32> tail{};std::array<uint8_t,16>tag{};size_t n=0,t=0;const auto r=psa_aead_finish(&op_,tail.data(),tail.size(),&n,tag.data(),tag.size(),&t);const auto destroyed=psa_destroy_key(key_);key_=0;live_=false;
  if(r!=PSA_SUCCESS||destroyed!=PSA_SUCCESS||t!=16||cipher_.size()+n!=capture.size()){wipe(tail);wipe(tag);abort();return false;}
  cipher_.insert(cipher_.end(),tail.begin(),tail.begin()+n);cipher_.insert(cipher_.end(),tag.begin(),tag.end());out=std::move(cipher_);wipe(tail);wipe(tag);return true;
 }
};
// Finalize a complete native render into one bounded HTTPS packet. A worker
// owns the ciphertext; no network calls occur in the LVGL flush callback.
struct FramePacket{std::string metadata,frame_id;uint64_t seq=0,expires=0;std::vector<uint8_t> wire;~FramePacket(){wipe(wire);}};
class EspFrameSession {
 NativeFrameCapture capture_;EspFrameSealer sealer_;std::string origin_,owner_,box_,id_;std::array<uint8_t,12> iv_{};uint64_t seq_=0,issued_=0,expires_=0;bool mirror_=false,talk_=false;
 public:
 bool begin(const Link& l,std::string_view origin,uint64_t issued,uint64_t expires,bool mirror=false,bool talk=false){
  if(!valid(l)||(!mirror&&!l.last)||!siteOrigin(origin)||issued<1600000000000ULL||expires<=issued||expires-issued>120000)return false;
  Key site{};if(!espCrypto().digest(origin,site)||site!=l.site)return false;
  Nonce id{};if(!espCrypto().random(id)||psa_generate_random(iv_.data(),iv_.size())!=PSA_SUCCESS||!nonzero(iv_))return false;
  origin_=origin;owner_=tohex(l.owner);box_=tohex(l.box);id_=tohex(id);seq_=l.last;issued_=issued;expires_=expires;mirror_=mirror;talk_=mirror&&talk;
  if(!sealer_.begin(l.status,origin_,owner_,box_,id_,iv_,seq_,issued_,expires_))return false;
  return capture_.begin([this](std::span<const uint8_t> z){return sealer_.append(z);});
 }
 bool band(int x,int y,int w,int h,std::span<const uint8_t> p){try{return capture_.band(x,y,w,h,p);}catch(...){sealer_.abort();return false;}}
 bool finish(const Link& l,uint64_t now,FramePacket& out){
  if(now<issued_||now>=expires_||now-issued_>30000||l.last!=seq_||tohex(l.box)!=box_||tohex(l.owner)!=owner_||!sealer_.finish(capture_,out.wire))return false;
  Key digest{},proof{};size_t n=0;Nonce nonce{};
  const bool ok=psa_hash_compute(PSA_ALG_SHA_256,out.wire.data(),out.wire.size(),digest.data(),digest.size(),&n)==PSA_SUCCESS&&n==digest.size()&&espCrypto().random(nonce)&&ddmail::psa_hmac(l.reader,frameProofText(frameAad(origin_,owner_,box_,id_,seq_,issued_,expires_),tohex(digest),now,tohex(nonce))+(mirror_?(talk_?"\n1":"\n0"):""),proof);
  if(!ok){wipe(out.wire);out.wire.clear();wipe(digest);wipe(proof);return false;}
  out.frame_id=id_;out.seq=seq_;out.expires=expires_;
  out.metadata="{\"box\":\""+box_+"\",\"frame_id\":\""+id_+"\",\"seq\":"+std::to_string(seq_)+",\"issued\":"+std::to_string(issued_)+",\"expires\":"+std::to_string(expires_)+",\"iv\":\""+tohex(iv_)+"\",\"ts\":"+std::to_string(now)+",\"nonce\":\""+tohex(nonce)+"\",\"proof\":\""+tohex(proof)+"\""+(mirror_?(talk_?",\"talk\":true":",\"talk\":false"):"")+"}";
  wipe(digest);wipe(proof);return out.metadata.size()<=512;
 }
 void abort(){sealer_.abort();}
};
inline bool espPostFrame(EspHttpsSession& session,std::string_view origin,const FramePacket& p,uint64_t now,bool clockSynced){
 if(!clockSynced||!siteOrigin(origin)||now>=p.expires||p.metadata.empty()||p.metadata.size()>512||p.wire.size()<180||p.wire.size()>FrameMax+16)return false;
 const auto r=session.postFrame(origin,p.metadata,p.wire,true);
 return r.status==200&&r.body=="{\"received\":true,\"frame_id\":\""+p.frame_id+"\",\"seq\":"+std::to_string(p.seq)+"}";

}

}
