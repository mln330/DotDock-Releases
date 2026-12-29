#include "wisp/shell/dotdock_home.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#include "theme_internal.hpp"
#include <cassert>
#include <iostream>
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
 H home;home.start(screen,{wisp::hal::ScreenShapeKind::Rect,320,480,0});home.set_durable_device_link(true);home.set_apps_state(0,{},1,true,1798552800000ULL);home.set_status_link(true);
 auto step=[&](int x,int y,bool down){tx=x;ty=y;pressed=down;clockms+=30;lv_indev_read(touch);home.refresh();lv_timer_handler();lv_obj_update_layout(screen);lv_refr_now(d);};
 auto tap=[&](int x,int y){step(x,y,true);step(x,y,false);};
 auto click=[&](std::string_view text){lv_obj_update_layout(screen);lv_refr_now(d);auto* o=find(screen,text);if(!o){std::cerr<<"Missing "<<text<<"\n";std::abort();}lv_obj_scroll_to_view_recursive(o,LV_ANIM_OFF);lv_obj_update_layout(screen);lv_refr_now(d);lv_area_t a{};lv_obj_get_coords(o,&a);tap((a.x1+a.x2)/2,(a.y1+a.y2)/2);};
 auto status=[](std::string detail,bool evening,bool partial=false){return std::string("{\"version\":1,\"work\":[{\"title\":\"Project monitor observation\",\"detail\":\"")+detail+"\",\"blocked\":false}],\"completed\":[],\"reminders\":[{\"title\":\"Explicit appointment\",\"when\":\"2026-12-29 09:00 PT\",\"urgency\":0},{\"title\":\"Nearest reminder\",\"when\":\"2026-12-29 07:00 PT\",\"urgency\":0}],\"actions\":[],\"reports\":"+(partial?"null":evening?"[{\"title\":\"DotDock evening briefing\",\"summary\":\"Dec 29 · 6:03 PM PT · scheduled briefing\",\"detail\":\"Evening text\"}]":"[{\"title\":\"DotDock morning briefing\",\"summary\":\"Dec 29 · 6:08 AM PT · scheduled briefing\",\"detail\":\"Morning text\"}]")+",\"usage\":null}";};
 assert(home.apply_status_snapshot(status("First observation",false),7200000,0));
 click("Apps");click("Dot routines");click("Catch-up");assert(find(screen,"0 listed sections changed"));
 assert(home.apply_status_snapshot(status("Changed observation",false),7200000,0));assert(find(screen,"1 listed sections changed")&&find(screen,"Project monitor observation"));
 click("Mark seen on dock");assert(find(screen,"0 listed sections changed"));
 assert(home.apply_status_snapshot(status("Changed observation",true),7200000,0));assert(find(screen,"1 listed sections changed"));
 click("Back");click("Watchtower");assert(find(screen,"Structured monitor checks not synced")&&find(screen,"Changed observation"));
 click("Back");click("Next from Dot");assert(find(screen,"Nearest reminder")&&find(screen,"2026-12-29 07:00 PT"));
 click("Back");click("Briefing Library");assert(find(screen,"DotDock evening briefing")&&find(screen,"DotDock morning briefing"));
 click("DotDock morning briefing");assert(find(screen,"Morning text"));click("Back");
 // A valid new packet arriving before refresh after the old TTL expires is a new baseline, not a continuation.
 assert(home.apply_status_snapshot(status("Changed observation",true),1000,0));clockms+=1001;
 assert(home.apply_status_snapshot(status("Post-gap observation",true),7200000,0));assert(find(screen,"No archived briefing"));
 click("Back");click("Catch-up");assert(find(screen,"0 listed sections changed"));click("Back");click("Briefing Library");
 // Explicit local clear permits the current report to be observed anew.
 click("Clear local history");assert(home.apply_status_snapshot(status("Changed observation",true),7200000,0));assert(find(screen,"DotDock evening briefing"));
 click("Back");click("Delivery Receipts");assert(find(screen,"Receipts not synced"));
 click("Back");click("Quick Re-ask");assert(find(screen,"Text requests not enabled"));click("Go to talk");assert(!find(screen,"Text requests not enabled"));
 click("Inbox");click("Dot routines");click("Briefing Library");assert(find(screen,"DotDock evening briefing"));
 assert(home.apply_status_snapshot(status("Changed observation",true,true),7200000,0));assert(!find(screen,"DotDock evening briefing")&&find(screen,"No archived briefing"));
 // Verify re-link requires a newly received snapshot before old data is exposed.
 home.set_durable_device_link(false);home.set_durable_device_link(true);
 click("Back");click("Watchtower");assert(!find(screen,"Changed observation")&&find(screen,"Not synced"));
 assert(home.apply_status_snapshot(status("New scope observation",false),7200000,0));assert(find(screen,"New scope observation"));
 // Optional authenticated stage adapters must only change a real waiting state.
 home.set_wifi_setup([]{},[]{return true;});home.set_durable_pairing([](H::PairAction,unsigned){},"https://fixture-only.chatgpt.site");
 home.set_native_audio_gesture([](auto){return true;});click("Home");
 home.set_native_voice_progress(H::NativeVoiceProgress::Processing);assert(!find(screen,"Thinking…"));
 home.set_durable_voice_state(H::DurableVoiceUi::WaitingNative);assert(find(screen,"Waiting for Dot…"));
 home.set_native_voice_progress(H::NativeVoiceProgress::Queued);assert(find(screen,"Waiting for Dot…"));
 home.set_native_voice_progress(H::NativeVoiceProgress::Processing);assert(find(screen,"Thinking…"));
 home.set_native_voice_progress(H::NativeVoiceProgress::Failed);assert(find(screen,"Relay failed"));
 home.set_durable_voice_state(H::DurableVoiceUi::TimedOut);assert(find(screen,"Voice timed out"));
 home.set_native_voice_progress(H::NativeVoiceProgress::Processing);assert(!find(screen,"Thinking…"));
 home.set_durable_unlink_state(H::UnlinkUi::Pending);assert(!find(screen,"Morning text")&&!find(screen,"Evening text")&&!find(screen,"Nearest reminder"));
 std::cout<<"PASS native LVGL Apps/Inbox routine entry, catch-up mark seen, watch evidence, next reminder, archive/detail, explicit unsupported states, null scope and unlink\n";
}
