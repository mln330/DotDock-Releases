// Tests the exact firmware decoder with real AES-GCM and synthetic data only.
#define main legacy_fixture_main
#include "../native-pairing-client-fixture.cpp"
#undef main
#include "native-adapter.hpp"
#include <openssl/rand.h>
using namespace ddprod;
static std::string encrypted(std::string_view plain,uint64_t exp,uint64_t seq=5){
 Key k{};k.fill(0xcd);std::array<uint8_t,12> iv{};assert(RAND_bytes(iv.data(),iv.size())==1);
 std::array<uint8_t,16> tag{};const std::string aad="[1,\""+id+"\","+std::to_string(seq)+","+std::to_string(base)+","+std::to_string(exp)+"]";
 std::vector<uint8_t> out(plain.size()+16);auto* c=EVP_CIPHER_CTX_new();int n=0,total=0;
 assert(c&&EVP_EncryptInit_ex(c,EVP_aes_256_gcm(),nullptr,k.data(),iv.data())==1);
 assert(EVP_EncryptUpdate(c,nullptr,&n,(const unsigned char*)aad.data(),aad.size())==1);
 assert(EVP_EncryptUpdate(c,out.data(),&n,(const unsigned char*)plain.data(),plain.size())==1);total=n;
 assert(EVP_EncryptFinal_ex(c,out.data()+total,&n)==1);total+=n;
 assert(EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,16,tag.data())==1);EVP_CIPHER_CTX_free(c);out.resize(total);
 return aad.substr(0,aad.size()-1)+",\""+fh(iv)+"\",\""+fh(out)+"\",\""+fh(tag)+"\"]";
}
static bool scene(std::string_view raw){const auto p=wisp::from_json(raw,12);return p&&p.value().find("nodes");}
int main(){
 const auto enabled=nativeDecoder(ddmail::psa_decipher,scene,IdleViewScope::ProtectedWorkOnly);
 const auto disabled=nativeDecoder(ddmail::psa_decipher,scene,IdleViewScope::Disabled);
 const std::string good=R"({"version":1,"work":[{"title":"DotDock synthetic fixture","detail":"No actual user records","blocked":false}],"reports":[],"reminders":null,"actions":null,"usage":null})";
 const std::string bad=R"({"version":1,"work":[],"reports":[],"reminders":[{"title":"Synthetic reminder"}],"actions":null,"usage":null})";
 const std::string request(32,'b');const std::string voice="{\"version\":2,\"view_id\":\"voice-"+request+"\",\"title\":\"Synthetic\",\"nodes\":[]}";
 Key k{};k.fill(0xcd);Decoded d;
 const auto w=encrypted(good,base+7200000);
 assert(enabled(w,id,k,base,4,"",d)&&d.view==good);
 assert(!disabled(w,id,k,base,4,"",d)&&d.view.empty());
 assert(!enabled(w,id,k,base,5,"",d));
 assert(!enabled(w,id,k,base+7200000,4,"",d));
 assert(!enabled(w,id,k,base,4,request,d));
 assert(!enabled(encrypted(bad,base+120000),id,k,base,4,"",d));
 assert(!enabled(encrypted(good,base+7200001),id,k,base,4,"",d));
 const auto v=encrypted(voice,base+120000);
 assert(enabled(v,id,k,base,4,request,d)&&d.view==voice);
 assert(disabled(v,id,k,base,4,request,d));
 assert(!enabled(v,id,k,base,4,"",d));
 assert(!disabled(v,id,k,base,4,"",d));
 assert(!enabled(v,id,k,base,4,std::string(32,'c'),d));
 assert(!enabled(encrypted(voice,base+120001),id,k,base,4,request,d));
 auto tampered=w;tampered[tampered.size()-5]=tampered[tampered.size()-5]=='0'?'1':'0';
 assert(!enabled(tampered,id,k,base,4,"",d));
 std::cout<<"PASS firmware protected-work decoder: encrypted work/voice, scope, replay, expiry, wrong request, tamper; default denies idle data\n";
}
