#pragma once
#include "durable-native-client.hpp"
#include "../native-pairing.hpp"
#include "native-status.hpp"
#include "native-work-only.hpp"
#include "native-dashboard-status.hpp"
namespace ddprod {
using ValidateScene=bool(*)(std::string_view);
enum class IdleViewScope { LegacyFixture, Disabled, ProtectedWorkOnly, ProtectedDashboard };
// Use actual firmware envelope parser and authenticated decrypt. Native
// scene validator is called before the durable sequence can be committed.
inline Decoder nativeDecoder(ddmail::Decipher decrypt,ValidateScene validate,IdleViewScope idle=IdleViewScope::LegacyFixture){
 return [decrypt,validate,idle](std::string_view wire,std::string_view box,const Key& status,uint64_t now,uint64_t last,std::string_view request,Decoded& out){
  out={};if(!decrypt||!validate||(!request.empty()&&!hexid(request)))return false;
  std::vector<uint8_t> plain(ddmail::MaxPlain);ddmail::Opened result;
  if(!ddmail::open(wire,box,status,now,last,decrypt,plain,result)){ddmail::wipe(plain);return false;}
  std::string view(reinterpret_cast<const char*>(plain.data()),result.length);ddmail::wipe(plain);
  const auto parsed=wisp::from_json(view,12);const auto* id=(parsed&&parsed.value().type()==wisp::Value::Type::Map)?parsed.value().find("view_id"):nullptr;
  bool accepted=false;
  if(request.empty()&&idle!=IdleViewScope::LegacyFixture){
   accepted=!id&&((idle==IdleViewScope::ProtectedWorkOnly&&validateWorkOnlyStatus(view))||(idle==IdleViewScope::ProtectedDashboard&&validateDashboardStatus(view)))&&
     result.expires>now&&result.expires-now<=7200000&&result.issued<=now+30000;
  }else if(request.empty()&&!id&&validateNativeStatus(view))accepted=true;
  else accepted=id&&id->type()==wisp::Value::Type::String&&validate(view)&&
    (idle==IdleViewScope::LegacyFixture||(result.expires>now&&result.expires-now<=120000));
  if(accepted&&id){const std::string s=id->as_string();accepted=request.empty()?!s.starts_with("voice-"):s=="voice-"+std::string(request);}
  if(!accepted){for(volatile char& c:view)c=0;return false;}
  out={result.sequence,result.expires,std::move(view),result.issued};return true;
 };
}
// Called only after a human compared both independent codes and the server's
// durable active-state response was authenticated over the fixed TLS origin.
inline bool activateConfirmed(DurableLink& link,const ddmail::PairingSecrets& paired,const Key& site){
 Link confirmed;
 if(!ddmail::hex(paired.pairId,confirmed.box)||!ddmail::hex(paired.ownerScope,confirmed.owner))return false;
 confirmed.reader=paired.reader;confirmed.status=paired.status;confirmed.site=site;
 return link.activate(confirmed,site);
}
}
