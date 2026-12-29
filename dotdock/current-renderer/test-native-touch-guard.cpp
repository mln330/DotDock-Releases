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
 bool wifi=true;unsigned unlink_calls=0;H home;home.start(screen,{wisp::hal::ScreenShapeKind::Rect,320,480,0});home.set_wifi_setup([]{},[&]{return wifi;});home.set_durable_pairing([&](H::PairAction a,unsigned){if(a==H::PairAction::UnlinkConfirmed)++unlink_calls;},"https://fixture-only.chatgpt.site");home.set_durable_device_link(true);
 std::vector<H::NativeAudioGesture> gestures;home.set_native_audio_gesture([&](auto e){gestures.push_back(e);return true;});
 H::DisplayPreferences prefs;prefs.idle_cards=0;prefs.timeout_s=0;home.set_display_preferences([&]{return prefs;},[&](H::DisplayPreference p,int v,std::function<void(bool)> done){if(p==H::DisplayPreference::IdleCards)prefs.idle_cards=v;done(true);return true;},"fixture");
 home.set_status_link(true);home.set_clock_text("07:42","TUE, DEC 29");
 const char* status=R"({"version":1,"work":[{"title":"Private fixture project","detail":"Initial fixture","blocked":true}],"reminders":[],"actions":[],"reports":[],"usage":{"label":"Work/Codex weekly","percent":62,"reset_seconds":360000}})";
 assert(home.apply_status_snapshot(status,7200000,0));H::SoftwareUpdateStatus ota;ota.configured=true;home.set_software_update([&]{return ota;},[](auto){return true;});
 auto layout=[&]{lv_obj_update_layout(screen);lv_refr_now(d);};
 auto step=[&](int x,int y,bool down){tx=x;ty=y;pressed=down;now+=25;lv_indev_read(touch);home.refresh();lv_timer_handler();layout();};
 auto tap=[&](int x,int y){layout();step(x,y,true);step(x,y,false);};
 auto click=[&](unsigned id){layout();const auto p=center(action_obj(screen,id));tap(p.x,p.y);};
 auto slow_drag_return=[&](lv_point_t p){step(p.x,p.y,true);for(int j=1;j<=8;++j)step(p.x+2*j,p.y,true);for(int j=7;j>=0;--j)step(p.x+2*j,p.y,true);step(p.x,p.y,false);};
 click(103);assert(label(screen,"Settings"));
 auto p=center(action_obj(screen,820));slow_drag_return(p);assert(label(screen,"Settings")&&!label(screen,"Choose cards")&&guard.cancelled());
 // Tiny radial jitter is still an intentional tap.
 step(p.x,p.y,true);step(p.x+3,p.y+2,true);step(p.x-2,p.y+2,true);step(p.x+1,p.y-2,true);step(p.x+1,p.y-2,false);assert(label(screen,"Choose cards")&&!guard.cancelled());click(103);
 // Diagonal movement crosses the radial threshold despite each axis < 8px.
 p=center(action_obj(screen,820));step(p.x,p.y,true);step(p.x+6,p.y+6,true);step(p.x,p.y,true);step(p.x,p.y,false);assert(label(screen,"Settings")&&guard.cancelled());
 // Slow real native vertical scroll, not a simulated scroll offset; release over nav.
 auto* list=lv_obj_get_parent(action_obj(screen,304));step(160,370,true);for(int k=366;k>=194;k-=4)step(160,k,true);assert(lv_obj_get_scroll_y(list)>0);step(160,450,true);step(160,450,false);assert(label(screen,"Settings")&&guard.cancelled());
 // Actual status refresh destroys and recreates the pressed/scrolled object.
 list=lv_obj_get_parent(action_obj(screen,304));lv_obj_scroll_to_y(list,0,LV_ANIM_OFF);layout();
 step(160,370,true);for(int k=366;k>=194;k-=4)step(160,k,true);assert(lv_obj_get_scroll_y(list)>0);assert(home.apply_status_snapshot(status,7200000,0));layout();step(160,200,true);step(160,200,false);assert(label(screen,"Settings")&&!label(screen,"Choose cards"));
 // A sensor read error cannot become a false release or a new tap while held.
 list=lv_obj_get_parent(action_obj(screen,304));lv_obj_scroll_to_y(list,0,LV_ANIM_OFF);layout();p=center(action_obj(screen,820));step(p.x,p.y,true);read_ok=false;step(p.x,p.y,true);read_ok=true;step(p.x,p.y,true);step(p.x,p.y,false);assert(label(screen,"Settings")&&!label(screen,"Choose cards"));click(820);assert(label(screen,"Choose cards"));
 // Drag ending over voice and nav must not invoke actions. A new real tap still works.
 click(100);step(155,265,true);for(int k=270;k<=389;k+=7)step(155,k,true);step(170,389,true);step(170,389,false);assert(gestures.empty());tap(170,389);assert(gestures.size()==1&&gestures.back()==H::NativeAudioGesture::Start);home.cancel_native_audio_recording();home.set_durable_voice_state(H::DurableVoiceUi::Idle);const auto gestures_before=gestures.size();
 // Opaque idle cover: a drag doesn't dismiss; a normal tap consumes the click,
 // the next deliberate tap is the first action on the underlying voice button.
 prefs.idle_cards=1;now+=121000;home.refresh();layout();assert(label(screen,"Tap anywhere to return"));step(100,200,true);step(150,230,true);step(170,389,true);step(170,389,false);assert(label(screen,"Tap anywhere to return")&&gestures.size()==gestures_before);tap(170,389);assert(!label(screen,"Tap anywhere to return")&&gestures.size()==gestures_before);tap(170,389);assert(gestures.size()==gestures_before+1);home.cancel_native_audio_recording();home.set_durable_voice_state(H::DurableVoiceUi::Idle);prefs.idle_cards=0;now+=1000;home.refresh();
 // Long press remains legitimate while stationary; real drag never generates a
 // new long press or clicked event, even if the finger returns and pauses.
 unsigned long_count=0,click_count=0;auto* b=lv_button_create(lv_layer_top());lv_obj_set_pos(b,40,100);lv_obj_set_size(b,240,80);lv_obj_add_event_cb(b,[](lv_event_t* e){++*static_cast<unsigned*>(lv_event_get_user_data(e));},LV_EVENT_LONG_PRESSED,&long_count);lv_obj_add_event_cb(b,[](lv_event_t* e){++*static_cast<unsigned*>(lv_event_get_user_data(e));},LV_EVENT_CLICKED,&click_count);layout();
 step(120,135,true);now+=650;step(122,135,true);step(122,135,false);assert(long_count==1&&click_count==1&&!lv_obj_has_state(b,LV_STATE_PRESSED));
 step(120,135,true);step(142,135,true);step(120,135,true);now+=650;step(120,135,true);step(120,135,false);assert(long_count==1&&click_count==1&&!lv_obj_has_state(b,LV_STATE_PRESSED));lv_obj_delete(b);
#if LV_USE_BUTTONMATRIX
 // Real LVGL button matrix (same activation mechanism as actual keyboard).
 // Existing defaults can commit on DOWN; guard delays to intentional release.
 unsigned keys=0;auto* bm=lv_buttonmatrix_create(lv_layer_top());lv_obj_set_pos(bm,30,100);lv_obj_set_size(bm,260,100);static const char* map[]={"Delete",""};lv_buttonmatrix_set_map(bm,map);lv_obj_add_event_cb(bm,[](lv_event_t* e){++*static_cast<unsigned*>(lv_event_get_user_data(e));},LV_EVENT_VALUE_CHANGED,&keys);layout();step(135,150,true);assert(keys==0);step(151,150,true);step(135,150,true);step(135,150,false);assert(keys==0);tap(135,150);assert(keys==1);lv_obj_delete(bm);
#endif
#if LV_USE_KEYBOARD
 // Actual LVGL keyboard backspace is a special key previously committing on down.
 auto* ta=lv_textarea_create(lv_layer_top());lv_obj_set_pos(ta,10,190);lv_obj_set_size(ta,300,48);lv_textarea_set_text(ta,"abc");auto* kb=lv_keyboard_create(lv_layer_top());lv_obj_set_align(kb,LV_ALIGN_TOP_LEFT);lv_obj_set_pos(kb,10,250);lv_obj_set_size(kb,300,210);lv_keyboard_set_mode(kb,LV_KEYBOARD_MODE_TEXT_LOWER);lv_keyboard_set_textarea(kb,ta);layout();
 step(290,273,true);auto key=lv_buttonmatrix_get_button_text(kb,lv_buttonmatrix_get_selected_button(kb));assert(key&&std::strcmp(key,LV_SYMBOL_BACKSPACE)==0);assert(std::string_view(lv_textarea_get_text(ta))=="abc");step(275,273,true);step(290,273,true);step(290,273,false);assert(std::string_view(lv_textarea_get_text(ta))=="abc");tap(290,273);assert(std::string_view(lv_textarea_get_text(ta))=="ab");lv_obj_delete(kb);lv_obj_delete(ta);
#endif
 // Sensitive confirmation button: no real account action, callback fixture only.
 click(103);list=lv_obj_get_parent(action_obj(screen,304));lv_obj_scroll_to_y(list,9999,LV_ANIM_OFF);layout();click(303);click(311);assert(label(screen,"Unlink your Dot"));p=center(action_obj(screen,313));slow_drag_return(p);assert(unlink_calls==0&&label(screen,"Unlink your Dot"));click(313);assert(unlink_calls==1);
 std::cout<<"PASS actual native touch guard: radial jitter, latched return drag, real list scroll, redraw retarget, nav/voice isolation, controller read error, idle tap/drag, long press, keyboard and sensitive confirmation\n";
}
