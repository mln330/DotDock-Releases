#pragma once
#include <string_view>
namespace ddmail {
inline bool synthetic_site_origin(std::string_view s){
    constexpr std::string_view prefix="https://",suffix=".chatgpt.site";
    if(!s.starts_with(prefix)||!s.ends_with(suffix)||s.size()>160)return false;
    const auto host=s.substr(prefix.size());
    if(host.size()<=suffix.size()||host.front()=='-'||host.front()=='.')return false;
    for(char c:host)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='.'))return false;
    return host.find("..")==host.npos&&host.find(".-")==host.npos&&host.find("-.")==host.npos;
}
}
