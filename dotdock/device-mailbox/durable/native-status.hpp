#pragma once
#include "../native-envelope.hpp"
#include "wisp/base/json.hpp"
namespace ddprod {
using Value=wisp::Value;
inline bool statusKeys(const Value* x,std::initializer_list<const char*> keys){if(!x||x->type()!=Value::Type::Map||x->as_map().size()!=keys.size())return false;for(auto k:keys)if(!x->find(k))return false;return true;}
inline bool statusText(const Value* x,size_t max){if(!x||x->type()!=Value::Type::String)return false;const auto& s=x->as_string();if(s.empty()||s.size()>max)return false;for(size_t i=0;i<s.size();){unsigned char c=s[i];if(c<32||c==127)return false;if(c<128){++i;continue;}size_t bad=0,n=wisp::json_detail::utf8_sequence(s,i,&bad);if(!n)return false;i+=n;}return true;}
inline bool statusInt(const Value* x,int64_t lo,int64_t hi){return x&&x->type()==Value::Type::Int&&x->as_int()>=lo&&x->as_int()<=hi;}
inline bool statusBool(const Value* x){return x&&x->type()==Value::Type::Bool;}
inline bool statusList(const Value* x,size_t max,const std::function<bool(const Value&)>& f){if(!x)return false;if(x->is_null())return true;if(x->type()!=Value::Type::List||x->as_list().size()>max)return false;for(const auto& e:x->as_list())if(!f(e))return false;return true;}
inline bool validateNativeStatus(std::string_view raw){
 if(raw.empty()||raw.size()>6144)return false;
 auto p=wisp::from_json(raw,7);
 if(!p)return false;
 const Value& x=p.value();
 if(!(statusKeys(&x,{"version","work","reminders","actions","reports","usage"})||statusKeys(&x,{"version","work","reminders","actions","reports","usage","completed"}))||!statusInt(x.find("version"),1,1))return false;
 const auto detail=[](const Value& e){return statusText(e.find("title"),64)&&statusText(e.find("detail"),140);};
 if(!statusList(x.find("work"),12,[&](const Value& e){return statusKeys(&e,{"title","detail","blocked"})&&detail(e)&&statusBool(e.find("blocked"));}))return false;
 if(const auto* c=x.find("completed");c&&!statusList(c,8,[&](const Value& e){return statusKeys(&e,{"title","detail"})&&detail(e);}))return false;
 if(!statusList(x.find("reminders"),12,[](const Value& e){return statusKeys(&e,{"title","when","urgency"})&&statusText(e.find("title"),64)&&statusText(e.find("when"),80)&&statusInt(e.find("urgency"),0,2);}))return false;
 if(!statusList(x.find("actions"),12,[&](const Value& e){return statusKeys(&e,{"title","detail","due"})&&detail(e)&&statusBool(e.find("due"));}))return false;
 if(!statusList(x.find("reports"),12,[](const Value& e){return statusKeys(&e,{"title","summary","detail"})&&statusText(e.find("title"),64)&&statusText(e.find("summary"),140)&&statusText(e.find("detail"),1024);}))return false;
 const auto* u=x.find("usage");return u&&(u->is_null()||(statusKeys(u,{"label","percent","reset_seconds"})&&statusText(u->find("label"),22)&&statusInt(u->find("percent"),0,100)&&statusInt(u->find("reset_seconds"),1,31*86400)));
}
}
