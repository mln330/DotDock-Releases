#include "wisp/shell/dotdock_home.hpp"
#include "wisp/ui/touch_drag_guard.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#include "theme_internal.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>
using H=wisp::shell::DotDockHome;
static uint64_t now=100;
namespace wisp::os { uint64_t now_ms(){return now;} }
namespace wisp::ui { const lv_font_t* default_font(){return &lv_font_montserrat_16;} }
static uint16_t pixels[320*480];static int tx=0,ty=0;static bool pressed=false,read_ok=true;
static wisp::ui::TouchDragGuard guard;
static uint32_t tick(){return uint32_t(now);}
static void flush(lv_display_t* d,const lv_area_t*,uint8_t*){lv_display_flush_ready(d);}
static void input(lv_indev_t* i,lv_indev_data_t* d){
 // Same exact physical boundary entry as UiRuntime: no new coordinates on lift.
 if(pressed&&read_ok){d->point.x=tx;d->point.y=ty;d->state=LV_INDEV_STATE_PRESSED;}else d->state=LV_INDEV_STATE_RELEASED;
 guard.sample(i,*d,read_ok);
}
static bool label(lv_obj_t* o,const char* s){if(lv_obj_check_type(o,&lv_label_class)&&std::string_view(lv_label_get_text(o))==s)return true;for(uint32_t i=0;i<lv_obj_get_child_count(o);++i)if(label(lv_obj_get_child(o,i),s))return true;return false;}
static lv_obj_t* action_obj(lv_obj_t* o,unsigned id){if(lv_obj_has_flag(o,LV_OBJ_FLAG_CLICKABLE)&&reinterpret_cast<uintptr_t>(lv_obj_get_user_data(o))==id)return o;for(uint32_t i=0;i<lv_obj_get_child_count(o);++i)if(auto* found=action_obj(lv_obj_get_child(o,i),id))return found;return nullptr;}
static lv_point_t center(lv_obj_t* o){assert(o);lv_area_t a{};lv_obj_get_coords(o,&a);return {(a.x1+a.x2)/2,(a.y1+a.y2)/2};}
int main(){
 lv_init();lv_tick_set_cb(tick);auto* d=lv_display_create(320,480);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,pixels,nullptr,sizeof pixels,LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);lv_display_set_default(d);lv_sysmon_hide_performance(d);lv_display_set_theme(d,wisp::ui::detail::install_theme(d,wisp::ui::default_font()));
 auto* screen=lv_display_get_screen_active(d);lv_theme_apply(screen);auto* touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);lv_indev_set_display(touch,d);lv_indev_set_read_cb(touch,input);guard.install(touch);lv_indev_set_scroll_limit(touch,wisp::ui::TouchDragGuard::slop_px);
 bool wifi=true;H home;home.start(screen,{wisp::hal::ScreenShapeKind::Rect,320,480,0});home.set_wifi_setup([]{},[&]{return wifi;});
 H::DisplayPreferences prefs;unsigned writes=0;
 home.set_display_preferences([&]{return prefs;},[&](H::DisplayPreference p,int v,std::function<void(bool)> done){
   ++writes;if(p==H::DisplayPreference::IdleDelay)prefs.idle_delay_s=v;else if(p==H::DisplayPreference::Timeout)prefs.timeout_s=v;
   else if(p==H::DisplayPreference::IdleCards)prefs.idle_cards=v;done(true);return true;}, "dd12-test");
 auto layout=[&]{lv_obj_update_layout(screen);lv_refr_now(d);};
 auto step=[&](int x,int y,bool down){tx=x;ty=y;pressed=down;now+=25;lv_indev_read(touch);home.refresh();lv_timer_handler();layout();};
 auto click=[&](unsigned id){layout();auto p=center(action_obj(screen,id));step(p.x,p.y,true);step(p.x,p.y,false);};
 auto idle=[&](){return label(screen,"Tap anywhere to return");};
 auto activity=[&](){home.set_idle_standby(true);home.set_idle_standby(false);lv_display_trigger_activity(d);home.refresh();};
 auto advance=[&](uint64_t ms){now+=ms;home.refresh();layout();};
 // Native settings picker, visible exact selected delay, and status hint.
 click(103);click(820);assert(label(screen,"Screensaver delay: 2 min"));click(828);
 assert(label(screen,"Screensaver delay")&&label(screen,"2 min")&&label(screen,"30 min")&&label(screen,"Screen turns off first. Increase screen timeout to see cards."));
 assert(lv_obj_get_y(action_obj(screen,1032))-lv_obj_get_y(action_obj(screen,1030))-lv_obj_get_height(action_obj(screen,1030))>=8);
 auto p=center(action_obj(screen,1031));step(p.x,p.y,true);step(p.x+14,p.y,true);step(p.x,p.y,true);step(p.x,p.y,false);
 assert(writes==0&&prefs.idle_delay_s==120);
 step(p.x,p.y,true);step(p.x+2,p.y+2,true);step(p.x,p.y,false);
 assert(writes==1&&prefs.idle_delay_s==180&&label(screen,"Saved on device"));
 click(823);assert(label(screen,"Screensaver delay: 3 min"));click(821);click(837); // Never off
 assert(prefs.timeout_s==0);click(823);click(828);assert(label(screen,"Screen timeout stays independent."));
 click(100);activity();advance(179999);assert(!idle());advance(1);assert(idle());
 // Idle cover consumes the first tap; next session waits the full chosen interval.
 step(170,389,true);step(170,389,false);assert(!idle());advance(179900);assert(!idle());advance(100);assert(idle());
 home.set_idle_standby(true);assert(!idle());advance(200000);assert(!idle());home.set_idle_standby(false);home.refresh();assert(!idle());
 // Verify default delay and every short/equal display-off setting never enters.
 prefs.idle_delay_s=120;
 for(int off:{15,30,60,120,124}){prefs.timeout_s=off;advance(1000);activity();advance(120000);assert(!idle());}
 // 5 seconds remaining: a simple card can start; no rapid rotation.
 prefs.timeout_s=125;advance(1000);activity();advance(119999);assert(!idle());advance(1);assert(idle());advance(4000);assert(idle());
 home.set_idle_standby(true);assert(!idle());home.set_idle_standby(false);
 // Explicit Off stays off; no forced screen wake or timer extension.
 prefs.idle_cards=0;prefs.timeout_s=0;advance(1000);activity();advance(200000);assert(!idle());
 prefs.idle_cards=1;advance(1000);activity();advance(119999);assert(!idle());advance(1);assert(idle());
 std::cout<<"PASS actual native 320x480 screensaver delay picker, jitter/drag, default 120s, selected 180s, short/equal timeout, 5s residual, Never, dismissal, standby and Off\n";
}
