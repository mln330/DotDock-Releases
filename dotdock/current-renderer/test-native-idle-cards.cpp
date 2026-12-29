#include "wisp/shell/dotdock_home.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#include "theme_internal.hpp"
#include <cassert>
#include <iostream>
#include <cstdio>
#include <cstdlib>
using H=wisp::shell::DotDockHome;
static uint64_t clockms=100;
namespace wisp::os { uint64_t now_ms(){return clockms;} }
namespace wisp::ui { const lv_font_t* default_font(){return &lv_font_montserrat_16;} }
static uint16_t pixels[320*480];static int tx=0,ty=0;static bool pressed=false;
static uint32_t tick(){return uint32_t(clockms);}
static void flush(lv_display_t* d,const lv_area_t*,uint8_t*){lv_display_flush_ready(d);}
static void input(lv_indev_t*,lv_indev_data_t* d){d->point.x=tx;d->point.y=ty;d->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static lv_obj_t* find(lv_obj_t* o,std::string_view s){if(lv_obj_check_type(o,&lv_label_class)&&std::string_view(lv_label_get_text(o))==s)return o;for(uint32_t i=0;i<lv_obj_get_child_count(o);++i)if(auto* r=find(lv_obj_get_child(o,i),s))return r;return nullptr;}
int main(){
 lv_init();lv_tick_set_cb(tick);auto* d=lv_display_create(320,480);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,pixels,nullptr,sizeof pixels,LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);lv_display_set_default(d);lv_sysmon_hide_performance(d);lv_display_set_theme(d,wisp::ui::detail::install_theme(d,wisp::ui::default_font()));
 auto* screen=lv_display_get_screen_active(d);lv_theme_apply(screen);auto* touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);lv_indev_set_display(touch,d);lv_indev_set_read_cb(touch,input);
 H home;bool wifi=true;home.start(screen,{wisp::hal::ScreenShapeKind::Rect,320,480,0});home.set_wifi_setup([]{},[&]{return wifi;});home.set_durable_pairing([](H::PairAction,unsigned){},"https://fixture-only.chatgpt.site");home.set_durable_device_link(true);home.set_apps_state(0,{},1,true,1798552800000ULL);home.set_status_link(true);
 H::DisplayPreferences prefs;std::vector<H::NativeAudioGesture> gestures;home.set_native_audio_gesture([&](auto g){gestures.push_back(g);return true;});
 home.set_display_preferences([&]{return prefs;},[&](H::DisplayPreference p,int v,std::function<void(bool)> done){if(p==H::DisplayPreference::IdleCategories)prefs.idle_categories=v;done(true);return true;},"fixture");
 auto step=[&](int x,int y,bool down){tx=x;ty=y;pressed=down;clockms+=30;lv_indev_read(touch);home.refresh();lv_timer_handler();lv_obj_update_layout(screen);lv_refr_now(d);};
 auto tap=[&](int x,int y){step(x,y,true);step(x,y,false);};
 auto click=[&](std::string_view text){lv_obj_update_layout(screen);lv_refr_now(d);auto* o=find(screen,text);if(!o){std::cerr<<"Missing "<<text<<"\n";std::abort();}lv_obj_scroll_to_view_recursive(o,LV_ANIM_OFF);lv_obj_update_layout(screen);lv_refr_now(d);lv_area_t a{};lv_obj_get_coords(o,&a);tap((a.x1+a.x2)/2,(a.y1+a.y2)/2);};
 const auto status=[](const char* detail){return std::string(R"({"version":1,"work":[{"title":"Private project title","detail":")")+detail+R"(","blocked":true}],"completed":[],"reminders":[{"title":"Private reminder title","when":"2026-12-29 07:00 PT","urgency":0}],"actions":[],"reports":[],"usage":null})";};
 assert(home.apply_status_snapshot(status("Initial"),7200000,0));
 assert(home.apply_status_snapshot(status("Changed"),7200000,0));
 click("Setup");click("Display controls");click("Choose cards");assert(find(screen,"Screensaver cards")&&find(screen,"7-day progress · Off")&&find(screen,"News and ideas · Off"));
 click("Reminder time · Off");assert(prefs.idle_categories&wisp::shell::dotdock::IdleCountdown);click("7-day progress · Off");click("News and ideas · Off");assert(prefs.idle_categories==127);click("Back to display");click("Home");
 const auto root=lv_obj_get_child(screen,0);auto cover=[&](){return lv_obj_get_child(root,-1);};
 auto snap=[&](const char* name){lv_obj_update_layout(screen);lv_refr_now(d);if(const char* dir=std::getenv("DD_TEST_CAPTURE_DIR")){const auto path=std::string(dir)+"/"+name+".ppm";FILE* f=std::fopen(path.c_str(),"wb");assert(f);std::fprintf(f,"P6\n320 480\n255\n");for(auto x:pixels){unsigned char rgb[]={static_cast<unsigned char>(((x>>11)&31)*255/31),static_cast<unsigned char>(((x>>5)&63)*255/63),static_cast<unsigned char>((x&31)*255/31)};std::fwrite(rgb,1,3,f);}std::fclose(f);}};
 // Synthetic-only trusted hook fixture. No live gateway or data source.
 const std::string feed=R"({"version":1,"cards":[{"id":"1a2b3c4d5e6f7788","kind":"trend","observed_ms":1798552700000,"expires_ms":1798556400000,"metric":"action-lifecycle","tz":"PT","days":[{"date":"2026-12-23","start_ms":1798012800000,"end_ms":1798099200000,"opened":null,"closed":null},{"date":"2026-12-24","start_ms":1798099200000,"end_ms":1798185600000,"opened":2,"closed":1},{"date":"2026-12-25","start_ms":1798185600000,"end_ms":1798272000000,"opened":0,"closed":0},{"date":"2026-12-26","start_ms":1798272000000,"end_ms":1798358400000,"opened":3,"closed":2},{"date":"2026-12-27","start_ms":1798358400000,"end_ms":1798444800000,"opened":1,"closed":2},{"date":"2026-12-28","start_ms":1798444800000,"end_ms":1798531200000,"opened":3,"closed":4},{"date":"2026-12-29","start_ms":1798531200000,"end_ms":1798617600000,"opened":2,"closed":3}]},{"id":"2a2b3c4d5e6f7788","kind":"headline","observed_ms":1798552700000,"expires_ms":1798556400000,"topic":"making","headline":"Public fixture headline","why":"Public reason it matters","publisher":"Fixture publisher","published_ms":1798549200000},{"id":"3a2b3c4d5e6f7788","kind":"idea","observed_ms":1798552700000,"expires_ms":1798556400000,"topic":"making","title":"Try a small calibration coupon","detail":"Test the fit before printing the whole part"}]})";
 assert(home.apply_idle_snapshot(feed,1798552800000ULL,1798556400000ULL,1798552800000ULL+clockms-100));
 clockms+=12300;home.refresh();lv_obj_update_layout(screen);lv_refr_now(d);assert(find(cover(),"NEEDS YOU")&&find(cover(),"1")&&!find(cover(),"Private project title"));
 clockms+=8000;home.refresh();assert(find(cover(),"DAY IN MOTION")&&find(cover(),"2 opened · 3 closed")&&find(cover(),"—")&&find(cover(),"0"));snap("trend-dark");
 clockms+=8000;home.refresh();assert(find(cover(),"WORTH A LOOK")&&find(cover(),"Public fixture headline"));snap("headline-dark");
 clockms+=8000;home.refresh();assert(find(cover(),"IDEA FOR YOU")&&find(cover(),"Try a small calibration coupon"));snap("idea-dark");
 clockms+=8000;home.refresh();assert(find(cover(),"NEXT FROM DOT")&&!find(cover(),"Private reminder title"));
 clockms+=8000;home.refresh();assert(find(cover(),"CATCH-UP")&&find(cover(),"1"));
 // More selected cards than a finite timeout can display: next idle session resumes after the last card.
 home.set_idle_standby(true);home.set_idle_standby(false);clockms+=12300;home.refresh();lv_obj_update_layout(screen);lv_refr_now(d);assert(find(cover(),"ACTIVE WORK")||find(cover(),"YOUR DESK"));
 home.clear_idle_snapshot();assert(find(cover(),"Tap anywhere to return")&&!find(cover(),"Public fixture headline")&&!find(cover(),"Private project title"));
 step(170,389,true);assert(gestures.empty());step(170,389,false);assert(gestures.empty());tap(170,389);assert(gestures.size()==1&&gestures.back()==H::NativeAudioGesture::Start);
 home.cancel_native_audio_recording();home.set_durable_voice_state(H::DurableVoiceUi::Idle);
 home.set_idle_standby(true);assert(!find(screen,"Tap anywhere to return"));home.set_idle_standby(false);
 home.set_light_theme(true);prefs.text_size=2;clockms+=12300;home.refresh();assert(find(cover(),"Tap anywhere to return"));
 auto recorded=feed;recorded.replace(recorded.find("action-lifecycle"),16,"recorded-work-completions");for(size_t at=0;(at=recorded.find("\"opened\":",at))!=std::string::npos;){at+=9;auto end=recorded.find(',',at);recorded.replace(at,end-at,"null");}
 recorded.insert(recorded.size()-2,R"(,{"id":"4a2b3c4d5e6f7788","kind":"metric","observed_ms":1798552700000,"expires_ms":1798556400000,"metric":"open-user-actions","value":5})");
 assert(home.apply_idle_snapshot(recorded,1798552800000ULL,1798556400000ULL,1798552800000ULL+clockms-100));
 // New data does not forcibly replace the stable current card. Advance to recorded and exact metric.
 bool saw_recorded=false,saw_metric=false;for(unsigned i=0;i<8;++i){clockms+=8000;home.refresh();if(find(cover(),"RECORDED COMPLETIONS")){assert(find(cover(),"3 recorded today")&&find(cover(),"Selected work · retained milestones"));saw_recorded=true;snap("recorded-light");}if(find(cover(),"OPEN ACTION ITEMS")){assert(find(cover(),"5"));saw_metric=true;snap("metric-light");}}
 assert(saw_recorded&&saw_metric);
 // Revoke while a remote card is actually visible, then verify the cover remains and no stale public content.
 for(unsigned i=0;i<8&&!find(cover(),"WORTH A LOOK");++i){clockms+=8000;home.refresh();}
 assert(find(cover(),"WORTH A LOOK"));home.clear_idle_snapshot();assert(find(cover(),"Tap anywhere to return")&&!find(cover(),"Public fixture headline"));
 assert(home.apply_idle_snapshot(recorded,1798552800000ULL,1798556400000ULL,1798552800000ULL+clockms-100));
 // Advance wall and monotonic clocks past authenticated expiry before rendering again.
 clockms+=3600000;home.refresh();assert(find(cover(),"Tap anywhere to return")&&!find(cover(),"RECORDED COMPLETIONS")&&!find(cover(),"Public fixture headline"));
 home.set_durable_unlink_state(H::UnlinkUi::Pending);assert(!find(screen,"Public fixture headline")&&!find(screen,"Private reminder title"));
 std::cout<<"PASS actual native personalized idle rotation chart/headline/idea/countdown/catch-up, categories, opaque cover first touch, standby, theme and unlink\n";
}
