#include "wisp/shell/dotdock.hpp"
#include "wisp/base/json.hpp"
#include <emscripten/emscripten.h>
#include <string>
using namespace wisp; using namespace wisp::shell::dotdock;
static Session session; static std::string result;
extern "C" {
EMSCRIPTEN_KEEPALIVE void dd_reset(int paired) {session=Session{};session.paired(paired!=0);}
EMSCRIPTEN_KEEPALIVE int dd_prepare(const char* id,int now) {return bool(session.prepare(id,"Show a synthetic today brief",now));}
EMSCRIPTEN_KEEPALIVE const char* dd_confirm(int now) {auto r=session.confirm(now);if(!r)return "";result=r.value();return result.c_str();}
EMSCRIPTEN_KEEPALIVE int dd_accept(const char* json,int now){return bool(session.accepted(202,json,now));}
EMSCRIPTEN_KEEPALIVE const char* dd_inbox(const char* json,int now){auto r=session.inbox(json,now);if(!r)return "";List ids;for(auto& id:r.value())ids.emplace_back(id);result=to_json(Value(Map{{"ids",ids}}));return result.c_str();}
EMSCRIPTEN_KEEPALIVE int dd_state(){return int(session.state());}
EMSCRIPTEN_KEEPALIVE int dd_visible(int now){return session.visible(now)!=nullptr;}
EMSCRIPTEN_KEEPALIVE void dd_tick(int now){session.tick(now);}
EMSCRIPTEN_KEEPALIVE void dd_offline(){session.offline();}
EMSCRIPTEN_KEEPALIVE void dd_reveal(int now){session.reveal(now);}
}
