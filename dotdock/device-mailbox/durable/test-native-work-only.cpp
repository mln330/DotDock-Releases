#include "native-work-only.hpp"
#include <cassert>
#include <iostream>
using ddprod::validateWorkOnlyStatus;
int main(){
 const std::string base=R"({"version":1,"work":[{"title":"DotDock hardware validation","detail":"Synthetic public fixture only","blocked":false}],"completed":[{"title":"ExampleProject source check","detail":"Fixture completed"}],"reports":[{"title":"Project status","summary":"Fixture only","detail":"No real records"}],"reminders":null,"actions":null,"usage":null})";
 assert(validateWorkOnlyStatus(base));
 const auto reject=[&](std::string_view old,std::string_view value){auto a=base;auto i=a.find(old);assert(i!=std::string::npos);a.replace(i,old.size(),value);assert(!validateWorkOnlyStatus(a));};
 reject("\"reminders\":null","\"reminders\":[]");reject("\"actions\":null","\"actions\":[]");reject("\"usage\":null","\"usage\":{\"label\":\"Test\",\"percent\":1,\"reset_seconds\":1}");reject("DotDock hardware validation","");reject("ExampleProject source check",std::string(65,'x'));reject("Project status","");reject("\"version\":1","\"version\":2");
 std::cout<<"PASS native work-only status scope and seven invalid-feed rejects (synthetic fixtures only)\n";
}
