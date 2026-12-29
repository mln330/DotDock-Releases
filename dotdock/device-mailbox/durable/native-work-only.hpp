#pragma once
#include <functional>
#include "native-status.hpp"
namespace ddprod {
// Limited actual-device status scope. This is independent of public voice
// commissioning and must only run after a separately authenticated owner grant
// and verified protected storage/display. Never use it to unlock raw LAN pixels.
inline bool validateWorkOnlyStatus(std::string_view raw){
 if(!validateNativeStatus(raw))return false;
 auto p=wisp::from_json(raw,7);if(!p)return false;const auto& x=p.value();
 for(const auto* field:{"reminders","actions","usage"}){const auto* v=x.find(field);if(!v||!v->is_null())return false;}
 // The authenticated owner's gateway enforces approved project names.
 // This generic client validates exact schema, field bounds and item caps.
 const auto project=[](const Value& item){return statusText(item.find("title"),64);};
 const auto* work=x.find("work");
 if(!work||!statusList(work,3,project))return false;
 if(const auto* done=x.find("completed");done&&!statusList(done,1,project))return false;
 const auto* reports=x.find("reports");
 if(!reports||!statusList(reports,1,[&](const Value& r){const auto* t=r.find("title");return project(r)||(t&&t->type()==Value::Type::String&&t->as_string()=="Project status");}))return false;
 return true;
}
}
