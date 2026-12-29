#include "native-envelope.hpp"
#include <openssl/evp.h>
#include <iostream>
#include <sstream>
static bool decrypt(std::span<const uint8_t,32> key,std::span<const uint8_t,12> iv,std::string_view aad,
                    std::span<const uint8_t> cipher,std::span<const uint8_t,16> tag,
                    std::span<uint8_t> out,size_t& written){
    auto* ctx=EVP_CIPHER_CTX_new();int n=0,i=0;
    bool ok=ctx&&EVP_DecryptInit_ex(ctx,EVP_aes_256_gcm(),nullptr,key.data(),iv.data())==1&&
        EVP_DecryptUpdate(ctx,nullptr,&i,reinterpret_cast<const uint8_t*>(aad.data()),aad.size())==1&&
        EVP_DecryptUpdate(ctx,out.data(),&n,cipher.data(),cipher.size())==1&&
        EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_TAG,tag.size(),const_cast<uint8_t*>(tag.data()))==1&&
        EVP_DecryptFinal_ex(ctx,out.data()+n,&i)==1;
    if(ctx)EVP_CIPHER_CTX_free(ctx);written=ok?size_t(n+i):0;return ok;
}
int main(int argc,char** argv){
    if(argc!=5)return 2;ddmail::Key key{};if(!ddmail::hex(argv[1],key))return 2;
    std::string wire;std::getline(std::cin,wire);
    std::array<uint8_t,ddmail::MaxPlain> out{};ddmail::Opened result;
    bool ok=ddmail::open(wire,argv[2],key,std::stoull(argv[3]),std::stoull(argv[4]),decrypt,out,result);
    ddmail::wipe(key);
    if(!ok){for(auto v:out)if(v)return 3;return 1;}
    std::cout.write(reinterpret_cast<const char*>(out.data()),result.length);
    ddmail::wipe(out);return 0;
}
