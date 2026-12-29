#pragma once
#include "wisp/base/json.hpp"
#include <algorithm>
namespace wisp::shell::dotdock {
// The marker is prefixed only by the authenticated gateway public-only route.
// The legacy view_id and ordinary text node keep older firmware compatible.
// Defense in depth: reject any additional text/actions or arbitrary nodes.
inline bool public_snapshot(std::string_view spec){
 if(spec.empty()||spec.size()>3072)return false;
 auto p=from_json(spec,12);if(!p||p.value().type()!=Value::Type::Map)return false;
 const auto& v=p.value();auto get=[](const Value& x,std::string_view k){const auto* a=x.find(k);return a&&a->type()==Value::Type::String?a->as_string():std::string{};};
 auto exact=[](const Value& x,std::initializer_list<std::string_view> keys){if(x.type()!=Value::Type::Map||x.as_map().size()!=keys.size())return false;for(auto k:keys)if(!x.find(k))return false;return true;};
 const auto* ver=v.find("version"),*nodes=v.find("nodes");const auto title=get(v,"title"),id=get(v,"view_id");
 if(!exact(v,{"version","view_id","title","nodes"})||!ver||ver->type()!=Value::Type::Int||ver->as_int()!=2||title.empty()||title.size()>48||title.starts_with("Synthetic ")||!id.starts_with("voice-")||id.size()!=38||!nodes||nodes->type()!=Value::Type::List)return false;
 if(!std::all_of(id.begin()+6,id.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');}))return false;
 const auto& list=nodes->as_list();if(list.size()<2||list.size()>5||!exact(list.front(),{"type","text"})||get(list.front(),"type")!="text"||get(list.front(),"text")!="Public information")return false;
 for(size_t i=1;i<list.size();++i){
  const auto& n=list[i];const auto kind=get(n,"type");
  if(kind=="hero"){if(!exact(n,{"type","icon","label","value","detail"}))return false;}
  else if(kind=="rows"){const auto* children=n.find("children");if(!exact(n,{"type","children"})||!children||children->type()!=Value::Type::List||children->as_list().empty()||children->as_list().size()>6)return false;
   for(const auto& r:children->as_list())if(get(r,"type")!="row"||!exact(r,{"type","icon","label","primary","secondary"}))return false;}
  else return false;
 }
 return true;
}
}
