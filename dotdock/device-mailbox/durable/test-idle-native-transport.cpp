#include "idle-native-client.hpp"
#include "idle-native-vector.hpp"
#include "request-budget.hpp"
#include "wisp/shell/dotdock_idle_cards.hpp"
#include <openssl/evp.h>
#include <cassert>
#include <iostream>
using namespace ddprod;
struct MemoryStore final:ProtectedStore{
 Record b{};bool present=false,writeFail=false;unsigned writes=0;
 bool available()const override{return true;}
 LoadResult load(Record& r)override{if(!present)return LoadResult::Missing;r=b;return LoadResult::Found;}
 bool replace(const Record& r)override{++writes;if(writeFail)return false;b=r;present=true;return true;}
 bool erase()override{wipe(b);present=false;return true;}
};
static constexpr uint64_t base=1798400000000ULL;
static bool decipher(std::span<const uint8_t,32> key,std::span<const uint8_t,12> iv,std::string_view aad,std::span<const uint8_t> cipher,std::span<const uint8_t,16> tag,std::span<uint8_t> out,size_t& len){
 auto* c=EVP_CIPHER_CTX_new();if(!c)return false;int n=0,m=0;
 bool ok=EVP_DecryptInit_ex(c,EVP_aes_256_gcm(),nullptr,key.data(),iv.data())==1&&EVP_DecryptUpdate(c,nullptr,&n,reinterpret_cast<const unsigned char*>(aad.data()),aad.size())==1&&EVP_DecryptUpdate(c,out.data(),&n,cipher.data(),cipher.size())==1;
 m=n;ok=ok&&EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,16,const_cast<uint8_t*>(tag.data()))==1&&EVP_DecryptFinal_ex(c,out.data()+m,&n)==1;
 len=ok?m+n:0;EVP_CIPHER_CTX_free(c);return ok;
}
static std::string encrypt(std::string_view aad,std::string_view plain){
 Key key{};assert(ddmail::hex(idle_vector_key,key));std::array<uint8_t,12> iv{};iv.fill(0x53);std::array<uint8_t,16> tag{};
 std::vector<uint8_t> ctext(plain.size()+16);auto* c=EVP_CIPHER_CTX_new();int n=0,m=0;
 assert(c&&EVP_EncryptInit_ex(c,EVP_aes_256_gcm(),nullptr,key.data(),iv.data())==1);
 assert(EVP_EncryptUpdate(c,nullptr,&n,reinterpret_cast<const unsigned char*>(aad.data()),aad.size())==1);
 assert(EVP_EncryptUpdate(c,ctext.data(),&n,reinterpret_cast<const unsigned char*>(plain.data()),plain.size())==1);m=n;
 assert(EVP_EncryptFinal_ex(c,ctext.data()+m,&n)==1);m+=n;ctext.resize(m);
 assert(EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,16,tag.data())==1);EVP_CIPHER_CTX_free(c);
 return std::string(aad.substr(0,aad.size()-1))+",\""+tohex(iv)+"\",\""+tohex(ctext)+"\",\""+tohex(tag)+"\"]";
}
static std::string jsonEscape(std::string_view s){std::string o="\"";for(char c:s){if(c=='"'||c=='\\')o+='\\';o+=c;}return o+'"';}
int main(){
 const std::string origin="https://fixture-only.chatgpt.site";
 unsigned random=7,reads=0,writesBefore=0;Key derived{};
 Crypto crypto{
  .hmac=[](std::span<const uint8_t,32> k,std::string_view s,Key& out){size_t got=0;return EVP_Q_mac(nullptr,"HMAC",nullptr,"SHA256",nullptr,k.data(),k.size(),reinterpret_cast<const unsigned char*>(s.data()),s.size(),out.data(),out.size(),&got)!=nullptr&&got==out.size();},
  .random=[&](Nonce& n){n.fill(uint8_t(random++));return true;},
  .digest=[](std::string_view s,Key& out){unsigned int n=0;return EVP_Digest(s.data(),s.size(),out.data(),&n,EVP_sha256(),nullptr)==1&&n==out.size();}
 };
 MemoryStore store;Link seed;seed.box.fill(1);seed.owner.fill(2);seed.reader.fill(4);seed.status.fill(5);crypto.digest(origin,seed.site);
 assert(idleHkdf(crypto,seed.status,derived)&&tohex(derived)==idle_vector_key);
 DurableLink link(store);assert(link.activate(seed,seed.site));
 const auto box=tohex(seed.box),owner=tohex(seed.owner),grant=std::string("abababababababababababababababab");
 auto aad=[&](uint64_t seq,uint64_t issued,uint64_t expires,std::string_view own="",std::string_view host="",std::string_view boxOverride="",int rev=3){
  return "[\"dotdock/idle/v1\",\""+std::string(host.empty()?origin:host)+"\",\""+std::string(own.empty()?owner:own)+"\",\""+std::string(boxOverride.empty()?box:boxOverride)+"\","+std::to_string(rev)+",\""+grant+"\","+std::to_string(seq)+","+std::to_string(issued)+","+std::to_string(expires)+"]";
 };
 auto response=[&](std::string_view wire,std::string_view nonce,uint64_t seq){
  Key digest{},mac{};assert(crypto.digest(wire,digest)&&crypto.hmac(seed.reader,"dotdock/idle/read-receipt/v1\n"+origin+"\n"+owner+"\n"+box+"\n"+std::string(nonce)+"\n"+std::to_string(seq)+"\n"+tohex(digest),mac));
  return "{\"wire\":"+jsonEscape(wire)+",\"proof\":\""+tohex(mac)+"\"}";
 };
 enum Case{Golden,Replay,Restore,WrongOwner,WrongHost,WrongBox,WrongRevision,WrongNonce,Tampered,Expired,FutureIssued,TooLong,InvalidSchema,Malformed,Extra,Denied,Empty,Transient,NoTime,LongTransfer,CommitFail};
 Case mode=Golden;uint64_t t=base;
 Transport tx=[&](std::string_view host,std::string_view path,std::string_view body,size_t cap){
  assert(host==origin);
  if(path=="/durable/device/voice/request")return Reply{202,"{\"state\":\"requested\",\"request_id\":\""+std::string(32,'b')+"\",\"expires\":"+std::to_string(t+60000)+"}",t};
  ++reads;assert(path=="/durable/device/idle/read"&&cap==IdleMaxReply);
  auto p=wisp::from_json(body,2);assert(p&&p.value().as_map().size()==5);
  const auto& x=p.value();auto nonce=x.find("nonce")->as_string();const auto floor=uint64_t(x.find("last")->as_int());
  assert(x.find("box")->as_string()==box&&uint64_t(x.find("ts")->as_int())==t&&floor==link.linked()->last);
  Key proof{};assert(crypto.hmac(seed.reader,"dotdock/idle/read/v1\n"+origin+"\n"+owner+"\n"+box+"\n"+std::to_string(t)+"\n"+nonce+"\n"+std::to_string(floor),proof)&&x.find("proof")->as_string()==tohex(proof));
  if(mode==Golden){assert(tohex(proof)==idle_vector_requestProof&&nonce=="07070707070707070707070707070707");return Reply{200,"{\"wire\":"+jsonEscape(idle_vector_wire)+",\"proof\":\""+idle_vector_responseProof+"\"}",t+1};}
  if(mode==Denied)return Reply{403,"{\"error\":\"denied\"}",t+1};
  if(mode==Empty)return Reply{404,"{\"state\":\"empty\"}",t+1};
  if(mode==Transient)return Reply{0,"",t+1};
  const auto seq=mode==Replay?floor:floor+1;
  auto meta=aad(seq,mode==FutureIssued?t+1000:base,mode==Expired?t:mode==TooLong?base+7200001:base+120000,mode==WrongOwner?std::string(64,'9'):"",mode==WrongHost?"https://wrong.chatgpt.site":"",mode==WrongBox?std::string(32,'9'):"",mode==WrongRevision?2:3);
  auto wire=encrypt(meta,mode==InvalidSchema?"{\"version\":1,\"cards\":[{\"kind\":\"forbidden\"}]}":idle_vector_raw);
  if(mode==Tampered)wire[wire.size()-3]=wire[wire.size()-3]=='0'?'1':'0';
  auto r=response(wire,mode==WrongNonce?std::string(32,'b'):nonce,seq);
  if(mode==Extra)r.insert(r.size()-1,",\"extra\":true");
  if(mode==Malformed)r="not json";
  return Reply{200,r,mode==NoTime?0:mode==LongTransfer?t+15001:t+1};
 };
 DurableDeviceClient client(link,crypto,tx,{},origin);IdleSnapshot snapshot;
 const auto checker=[&](std::string_view raw,uint64_t issued,uint64_t expires,uint64_t now){
  assert(store.writes==writesBefore); // actual validation precedes NVS commit
  using namespace wisp::shell::dotdock;IdleFeed model;const bool ok=model.accept(raw,issued,expires,now,0,IdleTrend|IdlePublic);model.clear();return ok;
 };
 auto poll=[&](Case c){mode=c;writesBefore=store.writes;auto r=client.pollIdle(t,decipher,checker,snapshot);++t;return r;};
 assert(poll(Golden)==IdleReadStatus::Accepted&&snapshot.seq==1&&snapshot.issued==base&&snapshot.expires==base+120000&&snapshot.plaintext==idle_vector_raw&&link.linked()->last==1&&store.writes==writesBefore+1);
 assert(poll(Replay)==IdleReadStatus::Invalid&&snapshot.plaintext.empty()&&link.linked()->last==1);
 assert(poll(Restore)==IdleReadStatus::Accepted&&snapshot.seq==2&&snapshot.issued==base&&snapshot.expires==base+120000);
 for(auto c:{WrongOwner,WrongHost,WrongBox,WrongRevision,WrongNonce,Tampered,Expired,FutureIssued,TooLong,InvalidSchema,Malformed,Extra,NoTime,LongTransfer}){
  const auto floor=link.linked()->last;assert(poll(c)==IdleReadStatus::Invalid&&snapshot.plaintext.empty()&&link.linked()->last==floor&&store.writes==writesBefore);
 }
 assert(poll(Denied)==IdleReadStatus::Denied&&snapshot.plaintext.empty());
 assert(poll(Empty)==IdleReadStatus::Empty&&snapshot.plaintext.empty());
 assert(poll(Transient)==IdleReadStatus::Transient&&snapshot.plaintext.empty());
 auto before=reads;assert(client.pollIdle(0,decipher,checker,snapshot)==IdleReadStatus::NotAttempted&&reads==before);
 assert(client.requestVoice(t));assert(client.pollIdle(t,decipher,checker,snapshot)==IdleReadStatus::NotAttempted&&reads==before);
 client.clearVoiceRequest();store.writeFail=true;assert(poll(CommitFail)==IdleReadStatus::Invalid&&snapshot.plaintext.empty()&&!link.active());
 IdleCadence cadence;assert(cadence.due(10));cadence.attempted(10);cadence.completed(10,IdleReadStatus::Denied);assert(!cadence.due(600009)&&cadence.due(600010));
 cadence.attempted(600010);cadence.completed(600010,IdleReadStatus::Denied);assert(!cadence.due(1800009)&&cadence.due(1800010));
 cadence.attempted(1800010);cadence.completed(1800010,IdleReadStatus::Accepted);assert(!cadence.due(2400009)&&cadence.due(2400010)&&cadence.failures==0);
 // Synthetic monotonic trickle: a new data event every 500ms never resets
 // the absolute 3s budget, and real voice intent aborts at the next check.
 for(int64_t us=0;us<3000000;us+=500000)assert(requestBudgetAllows(us,true));
 assert(!requestBudgetAllows(3000000,true)&&!requestBudgetAllows(3000001,true)&&!requestBudgetAllows(-1,true));
 assert(requestBudgetAllows(500000,true,false)&&!requestBudgetAllows(500001,true,true));
 assert(requestBudgetAllows(15000000,false,true)&&!requestBudgetAllows(15000001,false));
 std::cout<<"PASS native idle client: independent Node HKDF/HMAC/GCM wire, exact nonce/origin/owner/box/revision/sequence/TTL, schema+NVS before output, restore/replay/tamper/denial/transient, pending voice and cadence\n";
}
