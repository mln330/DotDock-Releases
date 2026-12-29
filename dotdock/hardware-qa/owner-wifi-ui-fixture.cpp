#include "wisp/shell/dotdock_home.hpp"
#include "wisp/shell/dotdock_pair_code.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#include "theme_internal.hpp"
#include <cstdio>
#include <cstring>
#include <cassert>
static uint64_t virtual_ms=0;
namespace wisp::os { uint64_t now_ms(){return virtual_ms;} }
namespace wisp::ui { const lv_font_t* default_font(){return &lv_font_montserrat_16;} }
static lv_display_t* display;
static lv_indev_t* indev;
static uint16_t pixel[320*480];
static int x,y;static bool down;
static void flush(lv_display_t* d,const lv_area_t*,uint8_t*){lv_display_flush_ready(d);}
static void input(lv_indev_t*,lv_indev_data_t* d){d->point.x=x;d->point.y=y;d->state=down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static uint32_t tick(){return (uint32_t)virtual_ms;}
static void refresh(wisp::shell::DotDockHome& h){virtual_ms+=50;h.refresh();lv_timer_handler();lv_refr_now(display);}
static bool label_exists(lv_obj_t* obj,const char* text){
 if(lv_obj_check_type(obj,&lv_label_class)&&strcmp(lv_label_get_text(obj),text)==0)return true;
 for(unsigned i=0;i<lv_obj_get_child_count(obj);++i)if(label_exists(lv_obj_get_child(obj,i),text))return true;return false;
}
static void tap(wisp::shell::DotDockHome& h,int px,int py){x=px;y=py;down=true;lv_indev_read(indev);refresh(h);down=false;lv_indev_read(indev);refresh(h);}
int main(){
 lv_init();lv_tick_set_cb(tick);display=lv_display_create(320,480);lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(display,pixel,nullptr,sizeof pixel,LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(display,flush);lv_display_set_default(display);lv_sysmon_hide_performance(display);lv_display_set_theme(display,wisp::ui::detail::install_theme(display,wisp::ui::default_font()));
 auto* root=lv_display_get_screen_active(display);lv_theme_apply(root);
 indev=lv_indev_create();lv_indev_set_type(indev,LV_INDEV_TYPE_POINTER);lv_indev_set_display(indev,display);lv_indev_set_read_cb(indev,input);
 wisp::shell::DotDockHome h;h.start(root,{wisp::hal::ScreenShapeKind::Rect,320,480,0});refresh(h);
 assert(label_exists(root,"Link your Dot")&&!label_exists(root,"Set up Wi-Fi"));
 bool connected=false;int opened=0;h.set_wifi_setup([&]{++opened;},[&]{return connected;});refresh(h);
 assert(label_exists(root,"Set up Wi-Fi"));tap(h,160,388);assert(opened==1);
 connected=true;refresh(h);assert(label_exists(root,"Link your Dot")&&!label_exists(root,"Set up Wi-Fi"));tap(h,160,388);assert(opened==1);
 tap(h,277,449);assert(label_exists(root,"Wi-Fi: Connected"));tap(h,160,294);assert(opened==2);
 connected=false;refresh(h);assert(label_exists(root,"Set up Wi-Fi"));
 using A=wisp::shell::DotDockHome::PairAction;using U=wisp::shell::DotDockHome::PairUi;
 std::vector<std::pair<A,unsigned>> actions;h.set_pairing_qa([&](A a,unsigned g){actions.emplace_back(a,g);},"https://synthetic-pairing-qa.invalid.chatgpt.site");
 tap(h,44,449);connected=true;refresh(h);assert(label_exists(root,"Test secure link"));tap(h,160,388);assert(actions.size()==1&&actions.back().first==A::Begin);
 unsigned gen=actions.back().second;const std::string offer="{\"version\":1,\"pairId\":\""+std::string(32,'a')+"\",\"devicePublicKey\":\"04"+std::string(128,'b')+"\",\"expires\":1798190400000}";
 const std::string compact="https://synthetic-pairing-qa.invalid.chatgpt.site/pair#dd1=AaqqqqqqqqqqqqqqqqqqqqoEu7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7u7uwGirIACAA";
 assert(wisp::shell::pairing_qa_qr("https://synthetic-pairing-qa.invalid.chatgpt.site",std::string(32,'a'),"04"+std::string(128,'b'),1798190400000)==compact);
 assert(wisp::shell::pairing_qa_qr("https://evil.example",std::string(32,'a'),"04"+std::string(128,'b'),1798190400000).empty());
 assert(!h.pairing_qa_update(gen+1,U::Offer,offer));assert(!h.pairing_qa_update(gen,U::Active));assert(!h.pairing_qa_update(gen,U::Offer,"{}"));
 assert(h.pairing_qa_update(gen,U::Offer,offer));refresh(h);assert(label_exists(root,"Scan offer on phone. Expires in 5 minutes."));assert(!label_exists(root,"Offer cannot be displayed"));
 assert(!h.pairing_qa_update(gen,U::Compare,"abc123"));assert(h.pairing_qa_update(gen,U::Compare,"123456"));assert(label_exists(root,"123456"));
 assert(!h.pairing_qa_update(gen,U::Active));refresh(h);tap(h,160,327);assert(actions.back().first==A::CompareConfirmed);assert(!label_exists(root,"123456"));
 assert(h.pairing_qa_update(gen,U::Active));assert(label_exists(root,"Voice and account data remain offline."));refresh(h);tap(h,160,327);assert(actions.back().first==A::Sample);
 connected=false;refresh(h);assert(actions.back().first==A::Cancel);assert(!h.pairing_qa_update(gen,U::Active));assert(!h.pairing_qa_view(gen,"{}"));assert(label_exists(root,"Set up Wi-Fi"));
 connected=true;refresh(h);tap(h,160,388);gen=actions.back().second;assert(h.pairing_qa_update(gen,U::Offer,offer));refresh(h);tap(h,160,393);assert(actions.back().first==A::Cancel);assert(!h.pairing_qa_update(gen,U::Compare,"123456"));
 puts("PASS native UI: physical intent, bounded QR offer, separate compare consent, stale generation, disconnect/cancellation, and explicit synthetic-only status.");
 puts("PASS native UI: unbound offline, first-boot action, connected is not paired, Setup action, disconnect updates");
}
