#include "native-envelope.hpp"
#include "psa/crypto.h"
#include <algorithm>
namespace ddmail {
bool psa_decipher(std::span<const uint8_t,32> key,std::span<const uint8_t,12> iv,
                  std::string_view aad,std::span<const uint8_t> cipher,std::span<const uint8_t,16> tag,
                  std::span<uint8_t> output,size_t& written){
    written=0;if(psa_crypto_init()!=PSA_SUCCESS||cipher.size()>MaxPlain||output.size()<cipher.size())return false;
    psa_key_attributes_t attrs=PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attrs,PSA_KEY_TYPE_AES);psa_set_key_bits(&attrs,256);
    psa_set_key_usage_flags(&attrs,PSA_KEY_USAGE_DECRYPT);psa_set_key_algorithm(&attrs,PSA_ALG_GCM);
    psa_key_id_t handle=0;
    if(psa_import_key(&attrs,key.data(),key.size(),&handle)!=PSA_SUCCESS){psa_reset_key_attributes(&attrs);return false;}
    psa_reset_key_attributes(&attrs);
    std::vector<uint8_t> sealed(cipher.begin(),cipher.end());sealed.insert(sealed.end(),tag.begin(),tag.end());
    const auto rc=psa_aead_decrypt(handle,PSA_ALG_GCM,iv.data(),iv.size(),
        reinterpret_cast<const uint8_t*>(aad.data()),aad.size(),sealed.data(),sealed.size(),output.data(),output.size(),&written);
    const auto destroyed=psa_destroy_key(handle);
    wipe(sealed);
    if(rc!=PSA_SUCCESS||destroyed!=PSA_SUCCESS){written=0;wipe(output);return false;}return true;
}
}
namespace ddmail {
bool psa_hmac(std::span<const uint8_t,32> key,std::string_view input,std::array<uint8_t,32>& output){
    if(psa_crypto_init()!=PSA_SUCCESS)return false;
    psa_key_attributes_t attr=PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr,PSA_KEY_TYPE_HMAC);psa_set_key_bits(&attr,256);
    psa_set_key_usage_flags(&attr,PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attr,PSA_ALG_HMAC(PSA_ALG_SHA_256));
    psa_key_id_t h=0;
    if(psa_import_key(&attr,key.data(),key.size(),&h)!=PSA_SUCCESS){psa_reset_key_attributes(&attr);return false;}
    psa_reset_key_attributes(&attr);size_t written=0;
    const auto rc=psa_mac_compute(h,PSA_ALG_HMAC(PSA_ALG_SHA_256),reinterpret_cast<const uint8_t*>(input.data()),input.size(),output.data(),output.size(),&written);
    const auto closed=psa_destroy_key(h);
    if(rc!=PSA_SUCCESS||closed!=PSA_SUCCESS||written!=output.size()){wipe(output);return false;}return true;
}
}
