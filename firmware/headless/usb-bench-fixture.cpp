#include "main/usb_bench.hpp"
#include <cassert>
#include <iostream>
#include <vector>
using namespace ddusb;
static std::vector<Frame> feed(Parser& p,std::string_view text,uint64_t t=1){std::vector<Frame> out;for(uint8_t b:text){auto f=p.feed(b,t);if(f.kind!=Kind::None)out.push_back(std::move(f));}return out;}
int main(){Parser p;const std::string id(32,'a'),digest(64,'b'),raw="{\n\"sample\":true\n}";
 auto hdr="DDUSB1 VIEW "+id+" "+std::to_string(raw.size())+" "+digest+"\n";
 auto f=feed(p,hdr+raw+"\n");assert(f.size()==1&&f[0].kind==Kind::View&&f[0].id==id&&f[0].digest==digest&&f[0].payload==raw);
 for(auto n:{"0","0001","6145","99999","NaN"}){auto r=feed(p,"DDUSB1 VIEW "+id+" "+n+" "+digest+"\n");assert(r.size()==1&&r[0].kind==Kind::Error);}
 assert(feed(p,"DDUSB1 VIEW "+id+" 1 "+std::string(64,'Z')+"\n")[0].kind==Kind::Error);
 assert(feed(p,"DDUSB1 CANCEL "+id+"\n")[0].kind==Kind::Cancel);
 assert(feed(p,"DDUSB1 CANCEL wrong\n")[0].kind==Kind::Error);
 assert(feed(p,hdr+raw+"x\n")[0].kind==Kind::Error);
 assert(feed(p,std::string(MaxHeader+1,'X')+"\n")[0].kind==Kind::Error);
 assert(feed(p,hdr+raw.substr(0,3),10).empty());assert(p.tick(5010).kind==Kind::Error);assert(feed(p,"discard\n",5011).empty());
 auto once=feed(p,hdr+raw+"\n",5020);assert(once.size()==1&&once[0].kind==Kind::View);
 Seen cache;assert(cache.reserve(id)&&!cache.reserve(id));for(char c='b';c<='h';c++)assert(cache.reserve(std::string(32,c)));assert(!cache.reserve(std::string(32,'i')));
 // Reproduce physical COM3 exhaustion but keep authenticated one-use
 // pairing reply/local-feedback path separate from raw serial submissions.
 assert(!cache.admit(Kind::View,std::string(32,'i')));
 assert(!cache.admit(Kind::InternalView,"invalid"));
 for(unsigned i=0;i<100;i++)assert(cache.admit(Kind::InternalView,id));
 assert(!cache.admit(Kind::View,std::string(32,'i')));
 assert(feed(p,"DDUSB1 InternalView "+id+" 1 "+digest+"\nx\n")[0].kind==Kind::Error);
 assert(feed(p,hdr+raw+"\n")[0].kind==Kind::View);
 assert(feed(p,hdr+std::string(1,'\0')+"\n",5030)[0].kind==Kind::Error);
 const std::string wifi="66616b65 746573742d6f6e6c79";
 auto w="DDUSB1 WIFI "+id+" "+std::to_string(wifi.size())+" "+digest+"\n"+wifi+"\n";
 Parser wp(true);
 assert(feed(wp,w)[0].kind==Kind::Wifi);
 assert(feed(wp,"DDUSB1 WIFI_STATUS "+id+"\n")[0].kind==Kind::WifiStatus);
 assert(feed(p,"DDUSB1 WIFI_STATUS "+id+"\n")[0].kind==Kind::Error);
 assert(feed(p,"DDUSB1 WIFI "+id+" 20 "+digest+"\n")[0].kind==Kind::Error);
 assert(feed(wp,"DDUSB1 WIFI "+id+" 192 "+digest+"\n")[0].kind==Kind::Error);
 Parser mp(true,true);const std::string valid="{\"x\":1}";
 auto mb="DDUSB1 MAILBOX "+id+" "+std::to_string(valid.size())+" "+digest+"\n"+valid+"\n";
 assert(feed(mp,mb)[0].kind==Kind::Mailbox);
 assert(feed(wp,"DDUSB1 MAILBOX "+id+" 7 "+digest+"\n")[0].kind==Kind::Error);
 assert(feed(mp,"DDUSB1 MAILBOX "+id+" 513 "+digest+"\n")[0].kind==Kind::Error);
 const auto pair="DDUSB1 PAIRING "+id+" "+std::to_string(valid.size())+" "+digest+"\n"+valid+"\n";
 assert(feed(mp,pair)[0].kind==Kind::Pairing);assert(feed(wp,pair)[0].kind==Kind::Error);
 assert(feed(mp,"DDUSB1 PAIRING "+id+" 513 "+digest+"\n")[0].kind==Kind::Error);
 std::cout<<"PASS USB frame parser, exact bytes, malformed/overflow/timeout, cancel, one-use IDs and hard capacity\n";
}
