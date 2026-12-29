#pragma once
#include "durable-device.hpp"
#include <functional>
#include <vector>
#include <string>
namespace ddprod {
// Generic record wrapper: no plaintext record is ever passed to a flash blob
// store. The platform supplies a pre-existing dedicated hardware root and AEAD.
struct BlobStore {
 virtual bool available()const=0;
 virtual LoadResult load(std::string_view name,std::span<uint8_t>)=0;
 virtual bool replace(std::string_view name,std::span<const uint8_t>)=0;
 virtual bool erase(std::string_view name)=0;
 virtual ~BlobStore()=default;
};
struct SealCrypto {
 std::function<bool(std::string_view,Key&)> derive;
 std::function<bool(std::span<uint8_t,12>)> random;
 // Actual AES-256-GCM encryption/decryption, fixed IV/tag and domain AAD.
 std::function<bool(const Key&,std::span<const uint8_t,12>,std::string_view,std::span<const uint8_t>,std::span<uint8_t>,std::span<uint8_t,16>)> encrypt;
 std::function<bool(const Key&,std::span<const uint8_t,12>,std::string_view,std::span<const uint8_t>,std::span<const uint8_t,16>,std::span<uint8_t>)> decrypt;
};
class SealedRecords {
 BlobStore& raw_;SealCrypto crypto_;bool rootVerified_;
 public:
 SealedRecords(BlobStore& raw,SealCrypto c,bool rootVerified):raw_(raw),crypto_(std::move(c)),rootVerified_(rootVerified){}
 bool available()const{return rootVerified_&&raw_.available()&&crypto_.derive&&crypto_.random&&crypto_.encrypt&&crypto_.decrypt;}
 static bool known(std::string_view name){return name=="dd_link_s1"||name=="dd_wifi_s1"||name=="dd_origin_s1"||name=="dd_app_hide"||name=="dd_app_0_s1"||name=="dd_app_1_s1"||name=="dd_app_2_s1";}
 static size_t maxPlain(std::string_view name){return name=="dd_app_0_s1"||name=="dd_app_1_s1"||name=="dd_app_2_s1"?3400:256;}
 bool makeKey(std::string_view name,Key& key){return available()&&known(name)&&crypto_.derive("dotdock/nvs/aes256gcm/v1/"+std::string(name),key)&&nonzero(key);}
 LoadResult load(std::string_view name,std::span<uint8_t> out){
  wipe(out);if(!available()||!known(name)||out.empty()||out.size()>maxPlain(name))return LoadResult::Error;
  std::vector<uint8_t> wire(4+12+out.size()+16);const auto r=raw_.load(name,wire);
  if(r!=LoadResult::Found){wipe(wire);return r;}
  if(wire[0]!='D'||wire[1]!='D'||wire[2]!='S'||wire[3]!=1){wipe(wire);return LoadResult::Error;}
  Key k{};const bool ok=makeKey(name,k)&&crypto_.decrypt(k,std::span<const uint8_t,12>(wire.data()+4,12),"dotdock/nvs/record/v1/"+std::string(name),std::span<const uint8_t>(wire.data()+16,out.size()),std::span<const uint8_t,16>(wire.data()+16+out.size(),16),out);wipe(k);wipe(wire);if(!ok){wipe(out);return LoadResult::Error;}return LoadResult::Found;
 }
 bool replace(std::string_view name,std::span<const uint8_t> plain){
  if(!available()||!known(name)||plain.empty()||plain.size()>maxPlain(name))return false;
  std::vector<uint8_t> wire(4+12+plain.size()+16);wire[0]='D';wire[1]='D';wire[2]='S';wire[3]=1;Key k{};
  const auto iv=std::span<uint8_t,12>(wire.data()+4,12);
  const bool ok=makeKey(name,k)&&crypto_.random(iv)&&nonzero(iv)&&crypto_.encrypt(k,iv,"dotdock/nvs/record/v1/"+std::string(name),plain,std::span<uint8_t>(wire.data()+16,plain.size()),std::span<uint8_t,16>(wire.data()+16+plain.size(),16))&&raw_.replace(name,wire);
  wipe(k);wipe(wire);return ok;
 }
 bool erase(std::string_view name){return available()&&known(name)&&raw_.erase(name);}
};
class SealedLinkStore final:public ProtectedStore {
 SealedRecords& s_;
 public:
 explicit SealedLinkStore(SealedRecords& s):s_(s){}
 bool available()const override{return s_.available();}
 LoadResult load(Record& out)override{return s_.load("dd_link_s1",out);}
 bool replace(const Record& r)override{return s_.replace("dd_link_s1",r);}
 bool erase()override{return s_.erase("dd_link_s1");}
};
using WifiRecord=std::array<uint8_t,4+2+32+64>;
struct WifiCredentials {
 std::array<uint8_t,32> ssid{};std::array<uint8_t,64> password{};uint8_t ssidLen=0,passwordLen=0;
 WifiCredentials()=default;WifiCredentials(const WifiCredentials&)=delete;WifiCredentials& operator=(const WifiCredentials&)=delete;
 ~WifiCredentials(){clear();}void clear(){wipe(ssid);wipe(password);ssidLen=passwordLen=0;}
 bool set(std::string_view s,std::string_view p){clear();if(s.empty()||s.size()>32||p.size()<8||p.size()>64||s.find('\0')!=s.npos||p.find('\0')!=p.npos)return false;
  if(p.size()==64&&!std::all_of(p.begin(),p.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');}))return false;
  for(unsigned char c:p)if(c<32||c>126)return false;
  ssidLen=s.size();passwordLen=p.size();std::copy(s.begin(),s.end(),ssid.begin());std::copy(p.begin(),p.end(),password.begin());return true;}
};
class WifiStore {
 SealedRecords& s_;
 public:
 explicit WifiStore(SealedRecords& s):s_(s){}
 bool save(const WifiCredentials& c){WifiCredentials checked;if(c.ssidLen>32||c.passwordLen>64||!checked.set(std::string_view(reinterpret_cast<const char*>(c.ssid.data()),c.ssidLen),std::string_view(reinterpret_cast<const char*>(c.password.data()),c.passwordLen)))return false;
  WifiRecord r{};r[0]='D';r[1]='D';r[2]='W';r[3]=1;r[4]=checked.ssidLen;r[5]=checked.passwordLen;std::copy(checked.ssid.begin(),checked.ssid.end(),r.begin()+6);std::copy(checked.password.begin(),checked.password.end(),r.begin()+38);const bool ok=s_.replace("dd_wifi_s1",r);wipe(r);return ok;}
 LoadResult load(WifiCredentials& c){c.clear();WifiRecord r{};const auto status=s_.load("dd_wifi_s1",r);if(status!=LoadResult::Found){wipe(r);return status;}
  bool ok=r[0]=='D'&&r[1]=='D'&&r[2]=='W'&&r[3]==1&&r[4]>0&&r[4]<=32&&r[5]>=8&&r[5]<=64&&c.set(std::string_view(reinterpret_cast<const char*>(r.data()+6),r[4]),std::string_view(reinterpret_cast<const char*>(r.data()+38),r[5]));wipe(r);return ok?LoadResult::Found:LoadResult::Error;}
 bool forget(){return s_.erase("dd_wifi_s1");}
};
}
