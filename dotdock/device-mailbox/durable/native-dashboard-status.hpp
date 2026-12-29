#pragma once
#include "native-work-only.hpp"
namespace ddprod {
// The gateway's independent host-bound dashboard grant is required in addition
// to this exact native schema/compiler opt-in. No unrestricted idle view.
inline constexpr std::string_view DashboardUsageLabel="Work/Codex weekly";
inline bool dashboardDate(std::string_view s){
 auto n=[](std::string_view x,unsigned lo,unsigned hi){unsigned v=0;if(x.empty())return false;for(char c:x){if(c<'0'||c>'9')return false;v=v*10+unsigned(c-'0');}return v>=lo&&v<=hi;};
 return s.size()==10&&s[4]=='-'&&s[7]=='-'&&n(s.substr(0,4),0,9999)&&n(s.substr(5,2),1,12)&&n(s.substr(8,2),1,31);
}
inline bool dashboardWhen(std::string_view s){
 return (s.size()==19||s.size()==20)&&dashboardDate(s.substr(0,10))&&s[10]==' '&&s[13]==':'&&s[16]==' '&&
  (s[11]=='0'||s[11]=='1'||(s[11]=='2'&&s[12]<='3'))&&s[12]>='0'&&s[12]<='9'&&
  s[14]>='0'&&s[14]<='5'&&s[15]>='0'&&s[15]<='9'&&(s.substr(17)=="PT"||s.substr(17)=="UTC");
}
inline bool dashboardDue(std::string_view s){return s=="Open"||s=="Due now"||s=="No due date"||(s.starts_with("Due ")&&dashboardDate(s.substr(4)));}
inline bool validateDashboardStatus(std::string_view raw){
 if(!validateNativeStatus(raw))return false;
 auto p=wisp::from_json(raw,7);if(!p)return false;const auto& x=p.value();
 // The authenticated owner's gateway enforces approved project names.
 // This generic client validates exact schema, field bounds and item caps.
 const auto project=[](const Value& item){return statusText(item.find("title"),64);};
 if(!statusList(x.find("work"),3,project))return false;
 if(const auto* done=x.find("completed");done&&!statusList(done,1,project))return false;
 if(!statusList(x.find("reports"),1,[&](const Value& r){const auto* t=r.find("title");return project(r)||(t&&t->type()==Value::Type::String&&t->as_string()=="Project status");}))return false;
 if(!statusList(x.find("reminders"),6,[](const Value& r){return dashboardWhen(r.find("when")->as_string());}))return false;
 if(!statusList(x.find("actions"),6,[](const Value& a){return dashboardDue(a.find("detail")->as_string());}))return false;
 const auto* u=x.find("usage");return u&&(u->is_null()||(u->find("label")->as_string()==DashboardUsageLabel&&statusInt(u->find("reset_seconds"),1,7*86400)));
}
}
