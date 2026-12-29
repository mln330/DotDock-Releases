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
static constexpr auto pub=R"({"version":2,"view_id":"voice-11111111111111111111111111111111","title":"Weather","nodes":[{"type":"text","text":"Public information"},{"type":"hero","icon":"sun","label":"Forecast","value":"43 F","detail":"Example only"},{"type":"rows","children":[{"type":"row","icon":"check","label":"First row","primary":"1","secondary":"Example"},{"type":"row","icon":"check","label":"Second row","primary":"2","secondary":"Example"},{"type":"row","icon":"check","label":"Third row","primary":"3","secondary":"Example"},{"type":"row","icon":"check","label":"Fourth row","primary":"4","secondary":"Example"},{"type":"row","icon":"check","label":"Fifth row","primary":"5","secondary":"Example"},{"type":"row","icon":"check","label":"Sixth row","primary":"6","secondary":"Example"}]}]})";
static constexpr auto privateView=R"({"version":2,"view_id":"voice-22222222222222222222222222222222","title":"Unsaved reply","nodes":[{"type":"hero","icon":"sun","label":"Forecast","value":"43 F","detail":"Example only"}]})";
int main(){
 lv_init();lv_tick_set_cb(tick);auto* d=lv_display_create(320,480);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,pixels,nullptr,sizeof pixels,LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);lv_display_set_default(d);lv_sysmon_hide_performance(d);lv_display_set_theme(d,wisp::ui::detail::install_theme(d,wisp::ui::default_font()));
 auto* screen=lv_display_get_screen_active(d);lv_theme_apply(screen);auto* touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);lv_indev_set_display(touch,d);lv_indev_set_read_cb(touch,input);
 H home;home.start(screen,{wisp::hal::ScreenShapeKind::Rect,320,480,0});home.set_wifi_setup([]{},[]{return true;});home.set_durable_pairing([](H::PairAction,unsigned){},"https://fixture-only.chatgpt.site");home.set_durable_device_link(true);
 H::SavedApps disk{};H::SavedApp explicitlySaved{};unsigned saveCalls=0;
 home.set_apps_manager([&](auto act,unsigned slot,unsigned generation,H::SavedApp app){assert(act==H::AppsAction::Save&&slot==0&&generation==1);++saveCalls;explicitlySaved=std::move(app);return true;});
 home.set_apps_state(0,disk,1,true,1798500000000ULL);
 std::vector<H::NativeAudioGesture> gestures;home.set_native_audio_gesture([&](auto g){gestures.push_back(g);return true;});
 auto step=[&](int x,int y,bool down){tx=x;ty=y;pressed=down;clockms+=30;lv_indev_read(touch);home.refresh();lv_timer_handler();lv_obj_update_layout(screen);lv_refr_now(d);};
 auto tap=[&](int x,int y){step(x,y,true);step(x,y,false);};
 auto click=[&](std::string_view text){lv_obj_update_layout(screen);lv_refr_now(d);auto* o=find(screen,text);if(!o){std::cerr<<"Missing "<<text<<"\n";std::abort();}lv_area_t a{};lv_obj_get_coords(o,&a);tap((a.x1+a.x2)/2,(a.y1+a.y2)/2);};
 home.refresh();assert(gestures.empty());
 click("Push to talk");assert(gestures.size()==1&&gestures.back()==H::NativeAudioGesture::Start&&find(screen,"Stop recording")&&find(screen,"Cancel"));
 click("Cancel");assert(gestures.size()==2&&gestures.back()==H::NativeAudioGesture::Cancel&&find(screen,"Cancelling…"));
 home.set_durable_voice_state(H::DurableVoiceUi::Idle);
 click("Push to talk");click("Stop recording");assert(gestures.size()==4&&gestures.back()==H::NativeAudioGesture::Stop&&find(screen,"Sending…")&&find(screen,"Tap to cancel"));
 home.set_durable_voice_state(H::DurableVoiceUi::WaitingNative);assert(find(screen,"Waiting for Dot…")&&find(screen,"Tap to cancel"));
 clockms+=30001;home.refresh();assert(find(screen,"Dot taking longer"));home.set_native_voice_progress(H::NativeVoiceProgress::Processing);assert(find(screen,"Still thinking…"));
 click("Tap to cancel");assert(gestures.size()==5&&gestures.back()==H::NativeAudioGesture::Cancel&&find(screen,"Cancelling…"));
 home.set_durable_voice_state(H::DurableVoiceUi::Idle);
 home.set_durable_voice_state(H::DurableVoiceUi::WaitingNative);assert(home.show_public_view(pub,1798500000000ULL,120000));
 home.set_native_reply_audio(H::NativeReplyAudio::Waiting);
 assert(home.voice_view_visible("11111111111111111111111111111111"));
 assert(find(screen,"Save to Apps")&&find(screen,"Skip audio")&&find(screen,"Audio pending")&&saveCalls==0);
 auto answerArea=[&](){auto* o=find(screen,"Sixth row");assert(o);while(o&&!(lv_obj_has_flag(o,LV_OBJ_FLAG_SCROLLABLE)&&lv_obj_get_height(o)==203&&lv_obj_get_width(o)==288))o=lv_obj_get_parent(o);assert(o);return o;};
 lv_obj_update_layout(screen);lv_obj_scroll_to_y(answerArea(),80,LV_ANIM_OFF);lv_obj_update_layout(screen);lv_refr_now(d);
 const int scroll=lv_obj_get_scroll_y(answerArea());assert(scroll>0);
 click("Save to Apps");assert(saveCalls==1&&explicitlySaved.spec==pub);
 disk[0]=explicitlySaved;home.set_apps_state(0,disk,1,true,1798500000000ULL,"Saved to Apps");assert(find(screen,"Saved to Apps")&&find(screen,"Skip audio")&&lv_obj_get_scroll_y(answerArea())==scroll);
 home.set_native_reply_audio(H::NativeReplyAudio::Playing);assert(find(screen,"Stop audio")&&find(screen,"Saved to Apps")&&lv_obj_get_scroll_y(answerArea())==scroll);
 click("Stop audio");assert(gestures.size()==6&&gestures.back()==H::NativeAudioGesture::Cancel&&find(screen,"Weather")&&find(screen,"Saved to Apps"));
 home.set_native_reply_audio(H::NativeReplyAudio::Skipped);home.set_durable_voice_state(H::DurableVoiceUi::Idle);
 assert(find(screen,"Audio skipped")&&!find(screen,"Stop audio")&&!find(screen,"Skip audio")&&find(screen,"Weather")&&lv_obj_get_scroll_y(answerArea())==scroll);
 click("Apps");click("Weather");assert(find(screen,"Remove from Apps")&&find(screen,"43 F")&&!find(screen,"Audio pending"));click("Home");
 home.set_durable_voice_state(H::DurableVoiceUi::WaitingNative);assert(home.show_public_view(pub,1798500000001ULL,120000));home.set_native_reply_audio(H::NativeReplyAudio::Waiting);
 home.set_native_reply_audio(H::NativeReplyAudio::Complete);home.set_durable_voice_state(H::DurableVoiceUi::Idle);
 assert(find(screen,"Audio complete")&&!find(screen,"Skip audio")&&!find(screen,"Audio pending")&&find(screen,"Save to Apps")&&saveCalls==1);
 home.set_native_reply_audio(H::NativeReplyAudio::Unavailable);assert(find(screen,"Audio unavailable")&&find(screen,"Weather")&&find(screen,"Save to Apps"));
 click("Home");home.set_durable_voice_state(H::DurableVoiceUi::RelayFailed);assert(find(screen,"Relay failed"));home.set_durable_voice_state(H::DurableVoiceUi::Idle);assert(find(screen,"Push to talk"));
 std::cout<<"PASS actual native LVGL PTT touch, recording cancel, slow waiting/processing labels, pending-voice cancel, independent save pending/playing, skip preserves result, saved app reopen, completed/failed footer and no idle event\n";
}
