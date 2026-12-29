#include "wisp/shell/dotdock_home.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#include "theme_internal.hpp"
#include <cassert>
#include <iostream>
#include <vector>
using H=wisp::shell::DotDockHome;
static uint64_t now=100;
namespace wisp::os { uint64_t now_ms(){return now;} }
namespace wisp::ui { const lv_font_t* default_font(){return &lv_font_montserrat_16;} }
static uint16_t pixels[320*480]; static int tx=0,ty=0;static bool pressed=false;
static uint32_t tick(){return uint32_t(now);}
static void flush(lv_display_t* d,const lv_area_t*,uint8_t*){lv_display_flush_ready(d);}
static void input(lv_indev_t*,lv_indev_data_t* d){d->point.x=tx;d->point.y=ty;d->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static bool label(lv_obj_t* o,const char* s){if(lv_obj_check_type(o,&lv_label_class)&&std::string_view(lv_label_get_text(o))==s)return true;for(uint32_t i=0;i<lv_obj_get_child_count(o);++i)if(label(lv_obj_get_child(o,i),s))return true;return false;}
int main(){
 lv_init();lv_tick_set_cb(tick);
 auto* d=lv_display_create(320,480);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,pixels,nullptr,sizeof pixels,LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);lv_display_set_default(d);lv_sysmon_hide_performance(d);lv_display_set_theme(d,wisp::ui::detail::install_theme(d,wisp::ui::default_font()));
 auto* screen=lv_display_get_screen_active(d);lv_theme_apply(screen);
 auto* touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);lv_indev_set_display(touch,d);lv_indev_set_read_cb(touch,input);
 bool wifi=true;H home;home.start(screen,{wisp::hal::ScreenShapeKind::Rect,320,480,0});home.set_wifi_setup([]{},[&]{return wifi;});home.set_durable_pairing([](H::PairAction,unsigned){},"https://fixture.chatgpt.site");home.set_durable_device_link(true);
 std::vector<H::NativeAudioGesture> events;home.set_native_audio_gesture([&](auto e){events.push_back(e);return true;});
 H::DisplayPreferences prefs;home.set_display_preferences([&]{return prefs;},[&](H::DisplayPreference p,int v,std::function<void(bool)> done){if(p==H::DisplayPreference::IdleCards)prefs.idle_cards=v;done(true);return true;},"dd5-1.0.4");
 home.set_status_link(true);home.set_clock_text("07:42","TUE, DEC 29");
 const char* status=R"({"version":1,"work":[{"title":"Private project","detail":"Not on idle","blocked":true}],"reminders":[],"actions":[],"reports":[],"usage":{"label":"Work/Codex weekly","percent":62,"reset_seconds":360000}})";
 assert(home.apply_status_snapshot(status,7200000,0));
 auto step=[&](int x,int y,bool down){tx=x;ty=y;pressed=down;now+=30;lv_indev_read(touch);home.refresh();lv_timer_handler();lv_obj_update_layout(screen);lv_refr_now(d);};
 auto tap=[&](int x,int y){lv_obj_update_layout(screen);lv_refr_now(d);step(x,y,true);step(x,y,false);};
 home.refresh();lv_obj_update_layout(screen);lv_refr_now(d);
 assert(label(screen,"Quiet signal")&&label(screen,"1 listed item to review")&&label(screen,"Push to talk"));
 tap(150,45);assert(label(screen,"Allowance runway")&&label(screen,"62% remaining")&&label(screen,"More readings needed for estimate"));
 now+=901000;home.refresh();assert(label(screen,"62% remaining")&&label(screen,"Forecast needs a fresh reading"));
 tap(150,400);assert(label(screen,"Quiet signal"));
 assert(home.apply_status_snapshot(status,7200000,0));
 tap(285,450);tap(135,260); // Settings -> Display controls (no OTA callback in test)
 assert(label(screen,"Display controls"));tap(150,359); // local idle opt-in
 assert(prefs.idle_cards==1);
 tap(40,450); now+=31000;home.refresh();lv_obj_update_layout(screen);lv_refr_now(d);
 auto* root=lv_obj_get_child(screen,0);auto* cover=lv_obj_get_child(root,-1);
 assert(label(cover,"YOUR DESK")&&label(cover,"07:42")&&!label(cover,"Private project"));
 now+=8100;home.refresh();assert(label(cover,"QUIET SIGNAL")&&label(cover,"1")&&!label(cover,"Private project"));
 now+=8000;home.refresh();assert(label(cover,"WORK/CODEX WEEKLY")&&label(cover,"62%"));
 H::SoftwareUpdateStatus ota;ota.configured=true;ota.busy=true;ota.checking=true;
 home.set_software_update([&]{return ota;},[](auto){return true;});now+=1000;home.refresh();assert(label(cover,"Tap anywhere to return"));
 // Incoming approved status can rebuild Home behind the opaque cover, never disclose it.
 assert(home.apply_status_snapshot(status,7200000,0));assert(label(cover,"Tap anywhere to return")&&!label(cover,"Private project"));
 ota.busy=false;ota.checking=false;now+=300;home.refresh();
 step(170,389,true);assert(events.empty());step(170,389,false);assert(events.empty()); // consumed wake touch
 tap(170,389);assert(events.size()==1&&events.back()==H::NativeAudioGesture::Start);
 home.cancel_native_audio_recording();home.set_durable_voice_state(H::DurableVoiceUi::Idle);now+=31000;home.refresh();
 home.set_idle_standby(true);assert(!label(screen,"Tap anywhere to return"));now+=50000;home.refresh();assert(!label(screen,"Tap anywhere to return"));home.set_idle_standby(false);home.refresh();assert(!label(screen,"Tap anywhere to return"));
 home.set_durable_unlink_state(H::UnlinkUi::Pending);assert(!label(screen,"62% remaining")&&!label(screen,"Private project"));
 std::cout<<"PASS actual native LVGL allowance, quiet list, preference, rotation, click isolation, standby, and unlink\n";
}
