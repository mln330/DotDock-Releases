#pragma once
#include "sealed-store.hpp"
#include "nvs.h"
#include "esp_efuse.h"
#include "esp_hmac.h"
#include "esp_secure_boot.h"
#include "psa/crypto.h"
namespace ddprod {
class EspRawBlobStore final:public BlobStore {
 nvs_handle_t h_;
 public:
 explicit EspRawBlobStore(nvs_handle_t h):h_(h){}
 bool available()const override{return h_!=0;}
 LoadResult load(std::string_view name,std::span<uint8_t> out)override{
  if(!available()||!SealedRecords::known(name))return LoadResult::Error;
  const std::string n(name);size_t len=0;auto status=nvs_get_blob(h_,n.c_str(),nullptr,&len);
  if(status==ESP_ERR_NVS_NOT_FOUND)return LoadResult::Missing;
  if(status!=ESP_OK||len!=out.size())return LoadResult::Error;
  status=nvs_get_blob(h_,n.c_str(),out.data(),&len);return status==ESP_OK&&len==out.size()?LoadResult::Found:LoadResult::Error;
 }
 bool replace(std::string_view name,std::span<const uint8_t> wire)override{
  if(!available()||!SealedRecords::known(name))return false;
  const std::string n(name);return nvs_set_blob(h_,n.c_str(),wire.data(),wire.size())==ESP_OK&&nvs_commit(h_)==ESP_OK;}
 bool erase(std::string_view name)override{
  if(!available()||!SealedRecords::known(name))return false;
  const std::string n(name);const auto e=nvs_erase_key(h_,n.c_str());return(e==ESP_OK||e==ESP_ERR_NVS_NOT_FOUND)&&nvs_commit(h_)==ESP_OK;
 }
};
// Read-only hardware check. Do not auto-pick arbitrary existing keys: the
// slot must have been commissioned for DotDock explicitly. No efuse write API.
inline bool preexistingDedicatedRoot(unsigned slot,bool explicitlyDedicated){
 if(!explicitlyDedicated||slot>5)return false;
 const auto block=static_cast<esp_efuse_block_t>(EFUSE_BLK_KEY0+slot);
 return esp_efuse_get_key_purpose(block)==ESP_EFUSE_KEY_PURPOSE_HMAC_UP&&esp_efuse_get_key_dis_read(block)&&esp_efuse_get_key_dis_write(block);
}
// A hardware root blocks extraction of the record from a raw flash dump.
// It does not protect against malicious reflashed firmware without secure
// boot. Private dashboard activation requires the separately verified boot
// policy; this code deliberately does not enable secure boot or burn fuses.
inline bool privateBootRoot(unsigned slot,bool explicitlyDedicated){return preexistingDedicatedRoot(slot,explicitlyDedicated)&&esp_secure_boot_enabled();}
inline bool psaAeadKey(const Key& k,psa_key_usage_t usage,psa_key_id_t& h){
 if(psa_crypto_init()!=PSA_SUCCESS)return false;
 psa_key_attributes_t a=PSA_KEY_ATTRIBUTES_INIT;psa_set_key_type(&a,PSA_KEY_TYPE_AES);psa_set_key_bits(&a,256);psa_set_key_usage_flags(&a,usage);psa_set_key_algorithm(&a,PSA_ALG_GCM);
 const auto r=psa_import_key(&a,k.data(),k.size(),&h);psa_reset_key_attributes(&a);return r==PSA_SUCCESS;
}
inline bool espSeal(const Key& k,std::span<const uint8_t,12> iv,std::string_view aad,std::span<const uint8_t> plain,std::span<uint8_t> cipher,std::span<uint8_t,16> tag){
 if(cipher.size()!=plain.size()||plain.empty()||plain.size()>3400)return false;
 psa_key_id_t h=0;if(!psaAeadKey(k,PSA_KEY_USAGE_ENCRYPT,h))return false;
 std::vector<uint8_t> out(plain.size()+16);size_t len=0;const auto status=psa_aead_encrypt(h,PSA_ALG_GCM,iv.data(),iv.size(),reinterpret_cast<const uint8_t*>(aad.data()),aad.size(),plain.data(),plain.size(),out.data(),out.size(),&len);const auto destroyed=psa_destroy_key(h);
 const bool ok=status==PSA_SUCCESS&&destroyed==PSA_SUCCESS&&len==plain.size()+16;if(ok){std::copy_n(out.begin(),plain.size(),cipher.begin());std::copy_n(out.begin()+plain.size(),16,tag.begin());}wipe(out);return ok;
}
inline bool espUnseal(const Key& k,std::span<const uint8_t,12> iv,std::string_view aad,std::span<const uint8_t> cipher,std::span<const uint8_t,16> tag,std::span<uint8_t> plain){
 if(cipher.size()!=plain.size()||plain.empty()||plain.size()>3400)return false;
 psa_key_id_t h=0;if(!psaAeadKey(k,PSA_KEY_USAGE_DECRYPT,h))return false;
 std::vector<uint8_t> wire(cipher.size()+16);std::copy(cipher.begin(),cipher.end(),wire.begin());std::copy(tag.begin(),tag.end(),wire.begin()+cipher.size());size_t len=0;
 const auto status=psa_aead_decrypt(h,PSA_ALG_GCM,iv.data(),iv.size(),reinterpret_cast<const uint8_t*>(aad.data()),aad.size(),wire.data(),cipher.size()+tag.size(),plain.data(),plain.size(),&len);const auto destroyed=psa_destroy_key(h);wipe(wire);
 const bool ok=status==PSA_SUCCESS&&destroyed==PSA_SUCCESS&&len==plain.size();if(!ok)wipe(plain);return ok;
}
inline SealCrypto espSealedCrypto(unsigned slot,bool explicitlyDedicated){return {
 .derive=[slot,explicitlyDedicated](std::string_view domain,Key& out){return preexistingDedicatedRoot(slot,explicitlyDedicated)&&esp_hmac_calculate(static_cast<hmac_key_id_t>(slot),domain.data(),domain.size(),out.data())==ESP_OK;},
 .random=[](std::span<uint8_t,12> iv){return psa_crypto_init()==PSA_SUCCESS&&psa_generate_random(iv.data(),iv.size())==PSA_SUCCESS;},
 .encrypt=espSeal,.decrypt=espUnseal
};}
}
