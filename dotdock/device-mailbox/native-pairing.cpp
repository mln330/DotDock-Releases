#include "native-pairing.hpp"
#include <cstdio>
namespace ddmail {
namespace {
std::string tohex(std::span<const uint8_t> a){const char* d="0123456789abcdef";std::string s;s.reserve(a.size()*2);for(auto v:a){s+=d[v>>4];s+=d[v&15];}return s;}
bool validhex(std::string_view s,size_t n){if(s.size()!=n)return false;for(char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;return true;}
bool valid(const PairingResponse& r){return validhex(r.pairId,32)&&validhex(r.devicePublicKey,130)&&r.devicePublicKey.starts_with("04")&&validhex(r.serverPublicKey,130)&&r.serverPublicKey.starts_with("04")&&validhex(r.ownerScope,64)&&r.expires>=1600000000000ULL&&r.expires<=MaxExact;}
bool hash(std::string_view s,Key& out){size_t n=0;return psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(s.data()),s.size(),out.data(),out.size(),&n)==PSA_SUCCESS&&n==out.size();}
bool hkdf(std::span<const uint8_t> secret,std::span<const uint8_t> salt,std::string_view info,Key& out){
    psa_key_derivation_operation_t op=PSA_KEY_DERIVATION_OPERATION_INIT;
    const auto addr=reinterpret_cast<const uint8_t*>(info.data());
    const bool ok=psa_key_derivation_setup(&op,PSA_ALG_HKDF(PSA_ALG_SHA_256))==PSA_SUCCESS&&
      psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_SALT,salt.data(),salt.size())==PSA_SUCCESS&&
      psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_SECRET,secret.data(),secret.size())==PSA_SUCCESS&&
      psa_key_derivation_input_bytes(&op,PSA_KEY_DERIVATION_INPUT_INFO,addr,info.size())==PSA_SUCCESS&&
      psa_key_derivation_output_bytes(&op,out.data(),out.size())==PSA_SUCCESS;
    const auto rc=psa_key_derivation_abort(&op);if(!ok||rc!=PSA_SUCCESS){wipe(out);return false;}return true;
}
}
bool derivePairing(std::span<const uint8_t,32> shared,const PairingResponse& r,PairingSecrets& out){
    out.clear();if(!valid(r)||psa_crypto_init()!=PSA_SUCCESS)return false;
    std::string t="[1,\""+r.pairId+"\",\""+r.devicePublicKey+"\",\""+r.serverPublicKey+"\",\""+r.ownerScope+"\","+std::to_string(r.expires)+"]";
    Key salt{},seed{},sasKey{},digest{};std::array<uint8_t,16> box{};
    const bool ok=hex(r.pairId,box)&&hash(t,salt)&&hkdf(shared,salt,"dotdock/pairing/seed/v1",seed)&&
        hkdf(shared,salt,"dotdock/pairing/sas/v1",sasKey)&&psa_hmac(sasKey,t,digest)&&
        hkdf(seed,box,"dotdock/device-mailbox/v1/relay-reading",out.reader)&&
        hkdf(seed,box,"dotdock/device-mailbox/v1/relay-writing",out.writer)&&
        hkdf(seed,box,"dotdock/device-mailbox/v1/status-encryption",out.status);
    if(ok){uint32_t v=uint32_t(digest[0])<<24|uint32_t(digest[1])<<16|uint32_t(digest[2])<<8|digest[3];char c[7]{};snprintf(c,sizeof c,"%06u",unsigned(v%1000000));out.code=c;out.pairId=r.pairId;out.ownerScope=r.ownerScope;out.transcriptHash=tohex(salt);}else out.clear();
    wipe(salt);wipe(seed);wipe(sasKey);wipe(digest);return ok;
}
void PairingEphemeral::cancel(){if(handle_){psa_destroy_key(handle_);handle_=0;}offer_={};}
bool PairingEphemeral::begin(uint64_t now,PairingOffer& out){
    cancel();out={};if(now<1600000000000ULL||now>MaxExact-PairingOfferTtlMs||psa_crypto_init()!=PSA_SUCCESS)return false;
    psa_key_attributes_t attr=PSA_KEY_ATTRIBUTES_INIT;psa_set_key_type(&attr,PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));psa_set_key_bits(&attr,256);psa_set_key_usage_flags(&attr,PSA_KEY_USAGE_DERIVE);psa_set_key_algorithm(&attr,PSA_ALG_ECDH);
    const auto rc=psa_generate_key(&attr,&handle_);psa_reset_key_attributes(&attr);if(rc!=PSA_SUCCESS){cancel();return false;}
    std::array<uint8_t,65> pk{};std::array<uint8_t,16> id{};size_t n=0;
    if(psa_export_public_key(handle_,pk.data(),pk.size(),&n)!=PSA_SUCCESS||n!=pk.size()||pk[0]!=4||psa_generate_random(id.data(),id.size())!=PSA_SUCCESS){cancel();return false;}
    offer_={tohex(id),tohex(pk),now+PairingOfferTtlMs};out=offer_;return true;
}
bool PairingEphemeral::accept(const PairingResponse& r,uint64_t now,PairingSecrets& out){
    out.clear();if(!handle_||!valid(r)||now<1600000000000ULL||r.expires<=now||r.expires-now>PairingOfferTtlMs||r.expires!=offer_.expires||r.pairId!=offer_.pairId||r.devicePublicKey!=offer_.devicePublicKey){cancel();return false;}
    std::array<uint8_t,65> peer{};Key shared{};size_t n=0;bool ok=hex(r.serverPublicKey,peer)&&psa_raw_key_agreement(PSA_ALG_ECDH,handle_,peer.data(),peer.size(),shared.data(),shared.size(),&n)==PSA_SUCCESS&&n==shared.size()&&derivePairing(shared,r,out);
    wipe(shared);cancel();if(!ok)out.clear();return ok;
}
bool pairingDeviceProof(const PairingSecrets& s,std::string_view code,std::string& proof){
    proof.clear();if(!validhex(s.pairId,32)||!validhex(s.transcriptHash,64)||code.size()!=6||code!=s.code)return false;for(char c:code)if(c<'0'||c>'9')return false;
    std::string t="[\"dotdock/pairing/device-confirm/v1\",\""+s.pairId+"\",\""+s.transcriptHash+"\",\""+std::string(code)+"\"]";
    Key d{};bool ok=psa_hmac(s.reader,t,d);if(ok)proof=tohex(d);wipe(d);return ok;
}
bool pairingPhaseProof(const PairingSecrets& s,uint64_t now,std::string_view nonce,std::string& proof){
    proof.clear();if(!validhex(s.pairId,32)||!validhex(nonce,32)||now<1600000000000ULL||now>MaxExact)return false;
    std::string t="[\"dotdock/pairing/phase/v1\",\""+s.pairId+"\","+std::to_string(now)+",\""+std::string(nonce)+"\"]";Key d{};bool ok=psa_hmac(s.reader,t,d);if(ok)proof=tohex(d);wipe(d);return ok;
}
}
