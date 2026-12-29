#include "wisp/shell/native_talk_control.hpp"
#include <cassert>
#include <vector>
using C=wisp::shell::NativeTalkControl;
int main(){
  std::vector<C::Gesture> actions;
  bool accept=true;
  C::Send send=[&](auto x){actions.push_back(x);return accept;};
  C c;
  assert(!c.stop(send)&&actions.empty());
  assert(c.start(100,send)&&c.recording()&&actions.size()==1&&actions.back()==C::Gesture::Start);
  assert(!c.start(101,send)&&actions.size()==1); // release/duplicate gesture cannot finish
  assert(!c.expired(10099)&&c.expired(10100));
  assert(c.stop(send)&&!c.recording()&&actions.back()==C::Gesture::Stop);
  assert(!c.stop(send)&&actions.size()==2);
  assert(c.start(20000,send)); c.cancel(send);
  assert(!c.recording()&&actions.back()==C::Gesture::Cancel);
  auto n=actions.size();c.cancel(send);assert(actions.size()==n);
  assert(c.start(30000,send)); c.completed();assert(!c.recording()&&!c.stop(send));
  accept=false;assert(!c.start(40000,send)&&!c.recording());
  accept=true;assert(c.start(50000,send));accept=false;assert(!c.stop(send)&&!c.recording());
}
