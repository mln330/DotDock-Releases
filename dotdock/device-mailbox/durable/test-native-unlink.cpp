#include "durable-native-client.hpp"
#include <openssl/evp.h>
#include <cassert>
#include <iostream>
using namespace ddprod;
struct MemoryStore final:ProtectedStore{
 Record b{};bool present=false,writeFail=false,eraseFail=false;
 bool available()const override{return true;} LoadResult load(Record& r)override{if(!present)return LoadResult::Missing;r=b;return LoadResult::Found;}
 bool replace(const Record&r)override{if(writeFail)return false;b=r;present=true;return true;}
 bool erase()override{if(eraseFail)return false;wipe(b);present=false;return true;}
};
int main(){
 const std::string origin="https://fixture-only.chatgpt.site";
 Crypto crypto{
  .hmac=[](std::span<const uint8_t,32> k,std::string_view s,Key& out){size_t got=0;return EVP_Q_mac(nullptr,"HMAC",nullptr,"SHA256",nullptr,k.data(),k.size(),reinterpret_cast<const unsigned char*>(s.data()),s.size(),out.data(),out.size(),&got)!=nullptr&&got==out.size();},
  .random=[](Nonce& n){n.fill(7);return true;}, // deterministic fixture only
  .digest=[](std::string_view s,Key& out){unsigned int n=0;return EVP_Digest(s.data(),s.size(),out.data(),&n,EVP_sha256(),nullptr)==1&&n==out.size();}
 };
 MemoryStore store;Link original;original.box.fill(1);original.owner.fill(2);original.reader.fill(4);original.status.fill(5);crypto.digest(origin,original.site);
 const std::string box=tohex(original.box),owner=tohex(original.owner),bind=origin+"\n"+owner+"\n"+box;
 Key proof{},receipt{};assert(crypto.hmac(original.reader,"dotdock/durable/unlink/request/v1\n"+bind,proof));
 assert(crypto.hmac(original.reader,"dotdock/durable/unlink/receipt/v1\n"+bind,receipt));assert(proof!=receipt);
 const auto good="{\"unlinked\":true,\"receipt\":\""+tohex(receipt)+"\"}";
 int sends=0;unsigned step=0;
 Transport tx=[&](std::string_view o,std::string_view path,std::string_view body,size_t max){
  assert(o==origin&&path=="/durable/device/unlink"&&max==160&&body=="{\"box\":\""+box+"\",\"proof\":\""+tohex(proof)+"\"}");
  ++sends;if(step==0)return Reply{};if(step==1)return Reply{200,"{\"unlinked\":true,\"receipt\":\""+std::string(64,'0')+"\"}"};return Reply{200,good};
 };
 Decoder unused=[](auto&&...){assert(false);return false;};
 {
  DurableLink l(store);DurableDeviceClient c(l,crypto,tx,unused,origin);assert(l.activate(original,c.siteBinding()));assert(store.b[3]==1);
  assert(!c.unlink()&&sends==0);store.writeFail=true;assert(!l.markUnlinkPending()&&l.active()&&store.b[3]==1);store.writeFail=false;
  assert(l.markUnlinkPending()&&store.b[3]==2&&l.unlinkPending()&&!l.active()&&!l.linked()&&!l.canEnroll());assert(!l.commitSequence(1));
  std::string data;assert(!c.pollView(1798400000000ULL,data));assert(!c.requestVoice(1798400000000ULL));
  assert(!c.unlink()&&store.present&&sends==1); // request response lost
 }
 {
  DurableLink l(store);DurableDeviceClient bad(l,crypto,tx,unused,"https://different.chatgpt.site");assert(!bad.restore()&&!bad.unlink()&&sends==1);
  DurableDeviceClient c(l,crypto,tx,unused,origin);assert(c.restore()&&l.unlinkPending()&&!l.active()&&!l.canEnroll());
  step=1;assert(!c.unlink()&&store.present&&sends==2); // forged receipt
  step=2;store.eraseFail=true;assert(!c.unlink()&&l.unlinkPending()&&sends==3&&!l.canEnroll()); // revoked server, failed local write
 }
 {
  DurableLink l(store);DurableDeviceClient c(l,crypto,tx,unused,origin);assert(c.restore()&&l.unlinkPending());
  store.eraseFail=false;assert(c.unlink()&&!store.present&&!l.active()&&!l.unlinkPending()&&l.canEnroll()&&sends==4);
  Link newOwner;newOwner.box.fill(7);newOwner.owner.fill(8);newOwner.reader.fill(9);newOwner.status.fill(10);newOwner.site=original.site;
  assert(l.activate(newOwner,c.siteBinding())&&l.active()&&l.linked()->box==newOwner.box&&l.linked()->owner==newOwner.owner&&l.linked()->last==0);assert(!c.unlink()&&sends==4);
 }
 std::cout<<"PASS unlink persistent marker, no early network/erase or normal reads, wrong origin and forged receipt, lost response and failed erase retry across restart, fresh relink. Synthetic store and TLS fixture.\n";
}
