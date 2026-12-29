#include "wisp/shell/dotdock_home.hpp"
#include "wisp/shell/dotdock_public_app.hpp"
#ifdef DOTDOCK_PHYSICAL_PERF_TEST
#include "wisp/ui/ui_runtime.hpp"
#endif
#include "wisp/shell/dotdock_palette.hpp"
#include "wisp/shell/dotdock_pair_code.hpp"
#include "jost-fonts.inc"

#include <algorithm>
#include <cstdio>
#include <array>


#include "wisp/base/json.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#ifdef DOTDOCK_SYNTHETIC_DEMO
#include "wisp/shell/dotdock_fixture.hpp"
#endif
namespace wisp::shell {
namespace {
constexpr uint32_t bg = 0x141B1E, surface = 0x202B2E, text = 0xF1F3EF, muted = 0xA2B4B3,
                   teal = 0x73BDB1, orange = 0xDD9767, line = 0x344447;
#ifndef DOTDOCK_SYNTHETIC_DEMO
// A fixed local display exercise, not a Dot response, telemetry, or a remotely supplied view.
// Keep this literal separate from show_view(), which remains unavailable in production.
constexpr std::string_view local_workshop_sample = R"json({
  "version":2,"view_id":"sample-local-workshop","title":"Offline sample",
  "nodes":[
    {"type":"hero","icon":"material","label":"Example PLA","value":"380 g","detail":"Fixed sample values"},
    {"type":"rows","children":[
      {"type":"row","icon":"queue","label":"Print queue","primary":"3 jobs","secondary":"Demo"},
      {"type":"row","icon":"clock","label":"Print ETA","primary":"52m","secondary":"Demo"},
      {"type":"row","icon":"check","label":"Bed check","primary":"OK","secondary":"Demo"},
      {"type":"row","icon":"power","label":"Power","primary":"68 W","secondary":"Demo"}
    ]}
  ]
})json";
#endif
int64_t fixture_now() { return 1797984000 + static_cast<int64_t>(os::now_ms() / 1000); }
lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t colour, int radius = 18) {
    auto* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, aurora::rgb(colour), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    if(aurora::light&&w>=100&&h>=36&&(colour==surface||colour==0x202F31||colour==0x3A3028||colour==0x314441||colour==0x4A515A)){
        lv_obj_set_style_border_width(o,1,0);
        lv_obj_set_style_border_color(o,lv_color_hex(aurora::outline(colour)),0);
        lv_obj_set_style_border_post(o,true,0);
    }
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}
lv_obj_t* label(lv_obj_t* parent, int x, int y, int w, const std::string& value, int size = 16,
                uint32_t colour = text, bool center = false) {
    auto* o = lv_label_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_width(o, w);
    lv_obj_set_style_text_font(o,
                               aurora::font(size),
                               0);
    lv_obj_set_style_text_color(o, aurora::rgb(colour), 0);
    lv_label_set_long_mode(o, size >= 20 ? LV_LABEL_LONG_DOT : LV_LABEL_LONG_WRAP);
    if (size >= 20) lv_obj_set_height(o, size >= 48 ? 58 : size >= 32 ? 44 : 33);
    lv_label_set_text(o, value.c_str());
    if (center) lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
    return o;
}
// Data labels do not change nav, controls, or fixed headers. Match the
// full font line-height, truncate long previews with ellipsis, and leave
// full data accessible in the existing scrollable detail view.
lv_obj_t* data_label(lv_obj_t* parent,int x,int y,int w,const std::string& value,
                     int size,uint32_t colour=text,int lines=1){
    auto* o=label(parent,x,y,w,value,size,colour);
    const auto* font=size==18?&aurora::jost18:size==22?&aurora::jost22:aurora::font(size);
    lv_obj_set_style_text_font(o,font,0);
    lv_obj_set_style_text_line_space(o,0,0);
    lv_obj_set_style_pad_all(o,0,0);
    lv_label_set_long_mode(o,LV_LABEL_LONG_DOT);
    lv_obj_set_height(o,int(font->line_height)*lines);
    return o;
}
lv_obj_t* button(lv_obj_t* parent, int x, int y, int w, int h, const std::string& title,
                 unsigned id, void* self, lv_event_cb_t callback, uint32_t colour = surface) {
    auto* o = box(parent, x, y, w, h, colour, 16);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(o, reinterpret_cast<void*>(static_cast<uintptr_t>(id)));
    lv_obj_add_event_cb(o, callback, LV_EVENT_CLICKED, self);
    auto* t = label(o, 2, 0, w - 4, title, 16, colour == teal ? bg : text, true);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 0);
    return o;
}
void progress(lv_obj_t* parent, int x, int y, int w, unsigned percent) {
    box(parent, x, y, w, 5, line, 3);
    box(parent, x, y, w * int(percent) / 100, 5, orange, 3);
}
void mic(lv_obj_t* parent, int x, int y) {
    box(parent, x + 5, y, 8, 15, bg, 5);
    auto* u = box(parent, x, y + 5, 18, 16, teal, 9);
    lv_obj_set_style_border_color(u, aurora::rgb(bg), 0);
    lv_obj_set_style_border_width(u, 2, 0);
    box(parent, x + 4, y + 3, 10, 12, teal, 0);
    box(parent, x + 5, y, 8, 15, bg, 5);
    box(parent, x + 8, y + 21, 2, 5, bg, 1);
    box(parent, x + 3, y + 26, 12, 2, bg, 1);
}
#ifdef DOTDOCK_SYNTHETIC_DEMO
const char* profile_name(unsigned p) {
    return p == 1 ? "Offline" : p == 2 ? "No reply" : p == 3 ? "Expired" : "Normal";
}
#endif
}  // namespace
void DotDockHome::enable_ptt_demo(bool value) {enable_ptt_mode(value?1:0);}
void DotDockHome::enable_ptt_mode(unsigned mode) {
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if (ptt_!=Ptt::Off && ptt_!=Ptt::Idle) ptt_cancel();
    clear_ptt_view();if(!status_linked_){if(!work_demo_) { work_items_.clear();work_available_=false; }if(!completed_demo_){completed_items_.clear();completed_available_=false;}if(!reports_demo_) {daily_reports_.clear();reports_available_=false;}if(!attention_demo_){reminders_.clear();actions_.clear();reminders_available_=actions_available_=false;}}ptt_live_=mode==2;if(ptt_badge_)lv_label_set_text(ptt_badge_,ptt_live_?"Test":status_linked_?"Live":"Demo");ptt_=mode==1||mode==2?Ptt::Idle:Ptt::Off; shown_key_.clear(); if(root_)refresh();
#else
    (void)mode;
#endif
}
unsigned DotDockHome::take_ptt_event(){auto e=ptt_event_;ptt_event_=0;return e;}
void DotDockHome::ptt_cancel(){
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if(ptt_==Ptt::Off||ptt_==Ptt::Idle)return;
    clear_ptt_view();++ptt_generation_;ptt_event_=4;ptt_=Ptt::Idle;ptt_transcript_.clear();shown_key_.clear();
#endif
}
void DotDockHome::ptt_action(){
#ifdef DOTDOCK_SYNTHETIC_DEMO
    switch(ptt_){
        case Ptt::Idle:case Ptt::Reply:case Ptt::Error:
            ++ptt_generation_;ptt_transcript_.clear();ptt_error_=0;ptt_=Ptt::Permission;ptt_event_=1;break;
        case Ptt::Listening:case Ptt::Captured:ptt_=Ptt::Waiting;ptt_event_=2;break;
        case Ptt::Permission:case Ptt::Waiting:case Ptt::Sending:ptt_cancel();break;
        default:break;
    }
#endif
}
bool DotDockHome::ptt_update(unsigned generation,unsigned update,std::string_view value){
#ifndef DOTDOCK_SYNTHETIC_DEMO
    (void)generation;(void)update;(void)value;return false;
#else
    if(generation!=ptt_generation_||ptt_==Ptt::Off||ptt_==Ptt::Idle)return false;
    if(update==1&&ptt_==Ptt::Permission)ptt_=Ptt::Listening;
    else if((update==2&&ptt_==Ptt::Waiting)||(update==5&&ptt_==Ptt::Listening)){
        if(value.empty()||value.size()>500)return false;
        for(size_t i=0;i<value.size();){unsigned char c=value[i];if(c<32||c==127)return false;if(c<128){++i;continue;}size_t bad=0,n=json_detail::utf8_sequence(value,i,&bad);if(!n)return false;i+=n;}
        ptt_transcript_=std::string(value);if(update==5)ptt_=Ptt::Captured;else {ptt_=Ptt::Sending;ptt_event_=3;}
    }else if(update==3&&ptt_==Ptt::Sending&&!ptt_live_)ptt_=Ptt::Reply;
    else if(update==6&&ptt_==Ptt::Reply&&ptt_live_){ptt_=Ptt::Idle;++ptt_generation_;ptt_transcript_.clear();}
    else if(update>=10&&update<=16&&(ptt_!=Ptt::Reply||ptt_live_)&&ptt_!=Ptt::Error){if(ptt_live_)clear_ptt_view();ptt_error_=update;ptt_=Ptt::Error;ptt_transcript_.clear();}
    else return false;
    shown_key_.clear();if(root_)refresh();return true;
#endif
}
void DotDockHome::clear_ptt_view(){
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if(!ptt_view_until_)return;
    ptt_view_until_=0;generated_.load(dotdock::fixture::scene);
    if(page_==Page::Generated)page_=Page::Home;
    shown_key_.clear();if(root_)refresh();
#endif
}
bool DotDockHome::ptt_view(unsigned generation,std::string_view spec,unsigned ttl_ms){
#ifndef DOTDOCK_SYNTHETIC_DEMO
    (void)generation;(void)spec;(void)ttl_ms;return false;
#else
    if(!ptt_live_||generation!=ptt_generation_||ptt_!=Ptt::Sending||ttl_ms==0||ttl_ms>180000)return false;
    auto result=generated_.load(spec);if(!result)return false;
    ptt_=Ptt::Reply;ptt_transcript_.clear();ptt_view_until_=os::now_ms()+ttl_ms;
    page_=Page::Generated;shown_key_.clear();if(root_)refresh();return true;
#endif
}
void DotDockHome::render_ptt(lv_obj_t* content,int w){
    const char* title="Voice preview";const char* sub="Local rehearsal. No live Dot.";const char* card_title="Local voice test";const char* cta="Cancel";std::string body="No audio is sent to Dot.";
    switch(ptt_){
        case Ptt::Permission:title="Enable microphone";sub="Allow access on your phone.";card_title="Waiting for permission";body="Your browser will ask if needed.";break;
        case Ptt::Listening:title="Listening...";sub="Speak, then tap Stop.";card_title="Phone speech recognition";body="Tap Stop when you are done. No audio sent to Dot.";cta="Stop listening";break;
        case Ptt::Waiting:title="Finishing speech";sub="Finishing recognition...";card_title="Speech recognition";body="Waiting for your transcript.";break;
        case Ptt::Captured:title="Speech captured";sub="Tap Stop to finish.";card_title="Your transcript";body=ptt_transcript_;cta="Stop listening";break;
        case Ptt::Sending:title=ptt_live_?"Waiting for Dot":"Waiting for reply";sub=ptt_live_?"Your request is in progress.":"Local mock only.";card_title=ptt_live_?"Your request":"Local request";body=ptt_transcript_;break;
        case Ptt::Reply:title="Local reply received";sub="No live Dot was contacted.";card_title="Mock received";body=ptt_transcript_;cta="Ask again";break;
        case Ptt::Error:title="Voice unavailable";sub=ptt_live_?"Try again when ready.":"No request was sent.";card_title=ptt_live_?"Voice request":"Local voice test";body=ptt_error_==10?"Microphone permission denied.":ptt_error_==11?"On-device speech recognition unavailable.":ptt_error_==12?"No speech detected.":ptt_error_==13?"Microphone interrupted.":ptt_error_==14?"Voice request timed out.":ptt_error_==16?"Speech too long. Try a shorter request.":"Voice request could not finish.";cta="Try again";break;
        default:break;
    }
    label(content,20,12,w-40,title,24,text,true);label(content,20,48,w-40,sub,16,muted,true);
    auto* card=box(content,16,90,w-32,150,surface,18);lv_obj_add_flag(card,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(card,LV_DIR_VER);
    label(card,14,12,w-60,card_title,16,ptt_==Ptt::Listening?teal:orange);
    label(card,14,42,w-60,body,16,text);
    auto* b=button(content,14,300,w-28,49,cta,501,this,clicked,ptt_==Ptt::Error?surface:teal);
    lv_obj_set_style_radius(b,23,0);
    if(ptt_==Ptt::Listening)mic(b,27,10);
    label(content,16,264,w-32,ptt_live_?"Owner voice test":"Local voice demo / not linked",16,muted,true);
}
void DotDockHome::set_usage_demo(unsigned mode) {
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if(status_linked_)return;
    const auto now = os::now_ms();
    switch (mode) {
        case 0: usage_.set("Codex weekly",68,3*86400+6*3600,now); break;
        case 1: usage_.set("Codex weekly",9,85*60,now); break;
        case 2: usage_.set("Codex weekly",68,3*86400+6*3600,now,901); break;
        case 4: usage_.set("Codex 5-hour",42,47*60,now); break;
        case 5: usage_.set("Codex weekly",2,15*60,now); break;
        default: usage_.clear(); break;
    }
    shown_key_.clear();
    if (root_) refresh();
#else
    (void)mode;
#endif
}
void DotDockHome::set_identity(std::string name, uint32_t accent) {
    if (name.empty() || name.size() > 48) return;
    for (size_t i = 0; i < name.size();) {
        const unsigned char c = name[i];
        if (c < 32 || c == 127) return;
        if (c < 128) {
            ++i;
            continue;
        }
        size_t bad = 0;
        auto n = json_detail::utf8_sequence(name, i, &bad);
        if (!n) return;
        i += n;
    }
    name_ = std::move(name);
    accent_ = accent;
    shown_key_.clear();
    if (root_) render();
}
uint64_t DotDockHome::app_now() const {
    return apps_clock_?apps_clock_+os::now_ms()-apps_clock_mono_:0;
}
void DotDockHome::clear_app_reply(){
    native_reply_audio_=NativeReplyAudio::None;
    for(volatile char& c:pending_app_.spec)c=0;
    pending_app_={};app_offer_until_=0;opened_app_=-1;
}
void DotDockHome::clear_saved_apps(){
    clear_app_reply();for(auto& a:saved_apps_){for(volatile char& c:a.spec)c=0;a={};}
    apps_linked_=false;apps_busy_=false;apps_note_.clear();apps_clock_=0;
    if(page_==Page::Generated){generated_.detach();generated_=dotdock::SceneView{};page_=Page::Apps;}
}
void DotDockHome::set_apps_manager(AppsRequest request){apps_request_=std::move(request);}
void DotDockHome::set_apps_state(unsigned hidden,SavedApps apps,unsigned generation,bool linked,uint64_t clock,std::string note){
    if(apps_generation_!=generation){clear_saved_apps();clear_daily_history();idle_feed_.clear();idle_key_.clear();}
    apps_generation_=generation;apps_hidden_=hidden&15;apps_busy_=false;
    apps_linked_=linked&&durable_device_link_&&unlink_ui_==UnlinkUi::None;
    if(apps_linked_)saved_apps_=std::move(apps);else clear_saved_apps();
    apps_clock_=clock;apps_clock_mono_=os::now_ms();apps_note_=std::move(note);
    if(opened_app_>=0&&saved_apps_[opened_app_].spec.empty()){generated_.detach();generated_=dotdock::SceneView{};}
    shown_key_.clear();if(root_)refresh();
}
Result<void> DotDockHome::show_public_view(std::string_view spec,uint64_t issued,unsigned ttl_ms){
    if(!dotdock::public_snapshot(spec)||issued<1600000000000ULL||ttl_ms==0||ttl_ms>120000)
        return show_view(spec);
    auto result=show_view(spec);
    if(result&&apps_linked_&&apps_request_){
        pending_app_={generated_.title(),std::string(spec),issued};if(!apps_busy_)apps_note_.clear();app_offer_until_=os::now_ms()+ttl_ms;
        shown_key_.clear();if(root_)refresh();
    }
    return result;
}
void DotDockHome::app_change(AppsAction a,unsigned index,SavedApp item){
    if(apps_busy_)return;
    if(!apps_request_){
        if(a==AppsAction::Hide){apps_hidden_=index&15;apps_note_="Device storage unavailable; this session only.";}
        return;
    }
    if(!apps_request_(a,index,apps_generation_,std::move(item)))apps_note_="Could not save. Try again.";
    else {apps_busy_=true;apps_note_="Saving…";}
}
Result<void> DotDockHome::show_view(std::string_view spec) {
    clear_app_reply();
    if(unlink_ui_!=UnlinkUi::None)return Result<void>::err(ErrorCode::Unsupported,"Account unlink in progress");
#if !defined(DOTDOCK_SYNTHETIC_DEMO) && !defined(DOTDOCK_HEADLESS_VIEW_BENCH) && !defined(DOTDOCK_PHYSICAL_USB_BENCH) && !defined(DOTDOCK_APPLIANCE_DURABLE)
    (void)spec;
    return Result<void>::err(ErrorCode::Unsupported, "Owner-authorized live views are not enabled");
#else
    auto result = generated_.load(spec);
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
    if(result&&durable_device_link_)has_linked_public_view_=true;
#endif
    page_ = Page::Generated;
    shown_key_.clear();
    if (root_) refresh();
    return result;
#endif
}
void DotDockHome::start(lv_obj_t* parent, const hal::ScreenShape& shape) {
    const auto safe = hal::safe_rect(shape);
    width_ = safe.x2 - safe.x1 + 1;
    root_ = box(parent, safe.x1, safe.y1, width_, safe.y2 - safe.y1 + 1, bg, 0);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_EVENT_BUBBLE);
    clock_ = label(root_, 14, 7, 79, "--:--", 24);
    date_ = label(root_, 89, 11, width_ - 163, "YOUR DESK", 16, muted);
    usage_label_ = label(root_, 15, 39, 182, "Usage not linked", 16, muted);
    usage_track_ = box(root_, 185, 46, width_ - 218, 6, line, 3);
    usage_fill_ = box(usage_track_, 0, 0, 1, 6, teal, 3);
    // The existing compact usage row opens detail without another Home tile.
    label(root_,width_-29,33,20,">",20,teal,true);
    auto* allowance_hit=box(root_,8,33,width_-16,31,bg,0);
    lv_obj_set_style_bg_opa(allowance_hit,LV_OPA_TRANSP,0);
    lv_obj_add_flag(allowance_hit,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(allowance_hit,reinterpret_cast<void*>(uintptr_t(895)));
    lv_obj_add_event_cb(allowance_hit,clicked,LV_EVENT_CLICKED,this);
#ifdef DOTDOCK_SYNTHETIC_DEMO
    name_ = dotdock::fixture::display_name;
    session_.paired(true);
    generated_.load(dotdock::fixture::scene);
    usage_.set("Codex weekly",68,3*86400+6*3600,os::now_ms());
    work_items_={{"Workshop dashboard","Checking the display layout",false},{"Print material guide","Comparing filament options",false},{"Weekly planning","Preparing your next steps",false},{"Review a draft","Confirm before publishing",true}};
    work_available_=true;work_demo_=true;
    completed_items_={{"Organize spare filament","Completed the material inventory example."},{"Check print estimates","Prepared the sample print cost calculator."}};
    completed_available_=true;completed_demo_=true;
    daily_reports_={{"Morning brief","Projects and updates","Your day at a glance. Review your open items when convenient. Your Dot can surface the important things here."},{"Project progress","3 tasks in progress","Workshop dashboard, print material guide and weekly planning are in progress in this example."},{"Daily check-in","No new issues","Example report: no new issues flagged. This is not live telemetry."}};
    reports_available_=true;reports_demo_=true;
    reminders_={{"Water the plants","Today, 6 PM",1},{"Check printer supplies","Tomorrow, 9 AM",0}};
    actions_={{"Choose a print color","Needed today",true},{"Review weekly notes","No due date",false},{"Check spare nozzles","Later this week",false}};
    reminders_available_=actions_available_=true;attention_demo_=true;
    auto* pill = box(root_, width_ - 64, 8, 52, 25, 0x393028, 12);
    ptt_badge_=label(pill, 0, 1, 52, "Demo", 16, teal, true);
#else
    auto* pill = box(root_, width_ - 64, 8, 52, 25, surface, 12);
    ptt_badge_=label(pill, 0, 1, 52, "Offline", 16, muted, true);
#endif
    content_ = box(root_, 0, 65, width_, 359, bg, 0);
    const char* names[] = {"Home", "Apps", "Inbox", "Setup"};
    const char* icons[] = {LV_SYMBOL_HOME, LV_SYMBOL_LIST, LV_SYMBOL_ENVELOPE, LV_SYMBOL_SETTINGS};
    for (unsigned i = 0; i < 4; ++i) {
        nav_[i] = button(root_, 8 + int(i) * (width_ - 8) / 4, 424, (width_ - 32) / 4, 52,
                         "", 100 + i, this, clicked);
        auto* icon=label(nav_[i],0,5,(width_-32)/4,icons[i],20,muted,true);
        lv_obj_set_style_text_font(icon,&lv_font_montserrat_24,0);
        label(nav_[i],0,32,(width_-32)/4,names[i],16,muted,true);
    }
    blocker_dot_ = box(nav_[2], (width_ - 32) / 4 - 11, 7, 7, 7, orange, 4);
    refresh();
}
void DotDockHome::clicked(lv_event_t* e) {
    const auto id = static_cast<unsigned>(
        reinterpret_cast<uintptr_t>(lv_obj_get_user_data(lv_event_get_current_target_obj(e))));
#ifdef DOTDOCK_PHYSICAL_PERF_TEST
    if(id>=100&&id<=103)wisp::ui::UiRuntime::mark_native_navigation(id-100);
#endif
    static_cast<DotDockHome*>(lv_event_get_user_data(e))->action(id);
}
void DotDockHome::set_native_audio_gesture(std::function<bool(NativeAudioGesture)> fn){
    cancel_native_audio_recording();native_audio_gesture_=std::move(fn);shown_key_.clear();if(root_)refresh();
}
void DotDockHome::cancel_native_audio_recording(){
    if(native_talk_.recording()){native_talk_.cancel(native_audio_gesture_);shown_key_.clear();}
}
void DotDockHome::finish_native_audio_recording(){
    if(!native_talk_.recording())return;
    const bool ok=native_talk_.stop(native_audio_gesture_);
    durable_voice_ui_=ok?DurableVoiceUi::Connecting:DurableVoiceUi::Unavailable;
    durable_voice_until_=ok?os::now_ms()+25000:0;
    shown_key_.clear();
}
void DotDockHome::begin_sample() {
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if (session_.state() == dotdock::State::Queued || session_.state() == dotdock::State::Sending)
        return;
    note_.clear();
    listening_until_ = os::now_ms() + 1200;
    page_ = Page::Home;
#endif
}
void DotDockHome::set_wifi_setup(std::function<void()> open,std::function<bool()> connected){
    open_wifi_=std::move(open);wifi_connected_=std::move(connected);shown_key_.clear();
    if(root_)refresh();
}
void DotDockHome::set_software_update(std::function<SoftwareUpdateStatus()> read,
                                      std::function<bool(SoftwareUpdateAction)> request){
    read_software_update_=std::move(read);request_software_update_=std::move(request);
    software_update_sample_=0;shown_key_.clear();if(root_)refresh();
}
void DotDockHome::refresh_software_update(uint64_t now,bool force){
    if(!read_software_update_)return;
    if(!force&&now<software_update_sample_+250)return;
    software_update_sample_=now;
    auto next=read_software_update_();
    if(next==software_update_)return;
    // Keep active Cancel button stable while percent changes.
    auto old=software_update_;old.percent=next.percent;
    const bool progress_only=old==next;
    const bool banner_changed=software_update_.banner!=next.banner;
    software_update_=std::move(next);
    if(progress_only&&software_update_progress_&&page_==Page::SoftwareUpdate){
        lv_label_set_text(software_update_progress_,(std::to_string(std::min(100u,software_update_.percent))+"%").c_str());
    }else if(page_==Page::SoftwareUpdate||(page_==Page::Home&&banner_changed))shown_key_.clear();
}
void DotDockHome::set_pairing_qa(std::function<void(PairAction,unsigned)> callback,std::string origin){
    if(!pairing_qa_origin(origin)){callback={};origin.clear();}
    if(pairing_action_)cancel_pairing_qa();
    pairing_action_=std::move(callback);pairing_origin_=std::move(origin);shown_key_.clear();if(root_)refresh();
}
void DotDockHome::set_durable_pairing(std::function<void(PairAction,unsigned)> callback,std::string origin){
    set_pairing_qa(std::move(callback),std::move(origin));durable_pairing_=bool(pairing_action_);shown_key_.clear();if(root_)refresh();
}
bool DotDockHome::mirror_talk_available() const {
    return page_==Page::Home&&durable_pairing_&&durable_device_link_&&wifi_ready_&&durable_voice_ui_!=DurableVoiceUi::Connecting&&durable_voice_ui_!=DurableVoiceUi::WaitingPhone&&durable_voice_ui_!=DurableVoiceUi::WaitingNative&&!native_audio_gesture_;
}
void DotDockHome::set_durable_voice_state(DurableVoiceUi state){
    if(durable_voice_ui_==state&&!native_talk_.recording())return;
    native_talk_.completed();
    durable_voice_ui_=state;
    native_voice_wait_since_=state==DurableVoiceUi::WaitingNative?os::now_ms():0;native_voice_slow_=false;
    if(state==DurableVoiceUi::Idle||state==DurableVoiceUi::Unavailable||state==DurableVoiceUi::RelayFailed)durable_voice_until_=0;
    native_voice_progress_=NativeVoiceProgress::Unknown;
    durable_voice_until_=state==DurableVoiceUi::Connecting?os::now_ms()+25000:0;
    shown_key_.clear();if(root_)refresh();
}
void DotDockHome::set_native_voice_progress(NativeVoiceProgress stage){
    if(durable_voice_ui_!=DurableVoiceUi::WaitingNative||unlink_ui_!=UnlinkUi::None||native_voice_progress_==stage)return;
    native_voice_progress_=stage;
    shown_key_.clear();if(root_&&page_==Page::Home)refresh();
}
void DotDockHome::set_native_reply_audio(NativeReplyAudio state){
    if(unlink_ui_!=UnlinkUi::None||native_reply_audio_==state)return;
    native_reply_audio_=state;shown_key_.clear();if(root_&&page_==Page::Generated)refresh();
}
bool DotDockHome::voice_view_visible(std::string_view request)const{
    return unlink_ui_==UnlinkUi::None&&durable_device_link_&&page_==Page::Generated&&opened_app_<0&&!request.empty()&&generated_.view_id()=="voice-"+std::string(request);
}
void DotDockHome::set_durable_device_link(bool active){
    if(active&&unlink_ui_!=UnlinkUi::None)return;
    if(durable_device_link_==active)return;
    clear_daily_history();idle_feed_.clear();idle_current_id_.clear();idle_key_.clear();durable_device_link_=active;if(!active){has_linked_public_view_=false;cancel_native_audio_recording();clear_saved_apps();runway_.clear();}
    if(ptt_badge_){lv_label_set_text(ptt_badge_,active?"Linked":"Offline");lv_obj_set_style_text_color(ptt_badge_,aurora::rgb(active?teal:muted),0);}shown_key_.clear();if(root_)refresh();
}
// Own the visual privacy boundary immediately after local confirmation,
 // before the network worker receives any message. No stale account scene.
 void DotDockHome::set_durable_unlink_state(UnlinkUi state){
    if(unlink_ui_==state)return;
    unlink_ui_=state;
    if(state==UnlinkUi::None){page_=Page::Details;shown_key_.clear();if(root_)refresh();return;}
    page_=Page::UnlinkConfirm;durable_device_link_=false;has_linked_public_view_=false;clear_saved_apps();
    cancel_native_audio_recording();durable_voice_ui_=DurableVoiceUi::Idle;durable_voice_until_=0;
    // Explicitly wipe account snapshot strings, then release models.
    const auto erase=[](std::string& s){for(volatile char& c:s)c=0;s.clear();};
    for(auto& x:work_items_){erase(x.title);erase(x.detail);}
    for(auto& x:completed_items_){erase(x.title);erase(x.detail);}
    for(auto& x:daily_reports_){erase(x.title);erase(x.summary);erase(x.detail);}
    for(auto& x:reminders_){erase(x.title);erase(x.when);}
    for(auto& x:actions_){erase(x.title);erase(x.detail);}
    erase(detail_title_);erase(item_rendered_title_);erase(report_rendered_title_);
    erase(ptt_transcript_);erase(pairing_public_);erase(note_);erase(header_usage_text_);
    ++pairing_generation_;pairing_state_=PairUi::Idle;session_.lock();
    generated_.load("");generated_=dotdock::SceneView{};
    status_linked_=false;idle_feed_.clear();idle_current_id_.clear();idle_key_.clear();clear_status_snapshot();
    if(ptt_badge_){lv_label_set_text(ptt_badge_,"Offline");lv_obj_set_style_text_color(ptt_badge_,aurora::rgb(muted),0);}
    shown_key_.clear();if(root_)refresh();
 }

void DotDockHome::set_durable_site_selector(std::function<bool(std::string)> request){site_selector_=std::move(request);shown_key_.clear();if(root_)refresh();}
void DotDockHome::set_durable_site_save_result(bool ok){
    if(!site_saving_)return;
    site_saving_=ok;site_error_=ok?"Saved. Restarting DotDock…":"Could not save. Try again.";
    shown_key_.clear();if(root_)refresh();
}
void DotDockHome::site_text_changed(lv_event_t* e){
    auto* self=static_cast<DotDockHome*>(lv_event_get_user_data(e));
    if(!self||self->page_!=Page::SiteEntry)return;
    const auto* value=lv_textarea_get_text(static_cast<lv_obj_t*>(lv_event_get_target(e)));
    if(value)self->site_draft_=value;
}
void DotDockHome::cancel_pairing_qa(){
    if(pairing_action_&&pairing_state_!=PairUi::Idle)pairing_action_(PairAction::Cancel,pairing_generation_);
    ++pairing_generation_;pairing_state_=PairUi::Idle;pairing_public_.clear();
}
bool DotDockHome::pairing_qa_update(unsigned gen,PairUi next,std::string_view value){
    if(!pairing_action_||gen!=pairing_generation_||page_!=Page::Pairing||!wifi_ready_)return false;
    const auto old=pairing_state_;
    std::string public_value(value);
    if(next==PairUi::Offer){
        if(old!=PairUi::Starting||value.empty()||value.size()>300)return false;
        auto parsed=from_json(value,2);if(!parsed||parsed.value().type()!=Value::Type::Map||parsed.value().as_map().size()!=4)return false;
        const auto* version=parsed.value().find("version"),*id=parsed.value().find("pairId"),*pk=parsed.value().find("devicePublicKey"),*ttl=parsed.value().find("expires");
        auto hex=[](const Value* v,size_t n){if(!v||v->type()!=Value::Type::String||v->as_string().size()!=n)return false;for(char c:v->as_string())if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;return true;};
        if(!version||version->type()!=Value::Type::Int||version->as_int()!=1||!hex(id,32)||!hex(pk,130)||!pk->as_string().starts_with("04")||!ttl||ttl->type()!=Value::Type::Int||ttl->as_int()<1600000000000LL)return false;
        public_value=pairing_qa_qr(pairing_origin_,id->as_string(),pk->as_string(),uint64_t(ttl->as_int()));
        if(public_value.empty())return false;
    }else if(next==PairUi::Compare){
        if(old!=PairUi::Offer||value.size()!=6)return false;
        for(char c:value)if(c<'0'||c>'9')return false;
    }else if(next==PairUi::Active){
        if(old!=PairUi::Confirming||!value.empty())return false;
    }else if(next==PairUi::Failed){
        if(old==PairUi::Idle||!value.empty())return false;
    }else return false;
    pairing_state_=next;pairing_public_=std::move(public_value);shown_key_.clear();refresh();return true;
}
bool DotDockHome::pairing_qa_view(unsigned gen,std::string_view spec){
    if(!pairing_action_||gen!=pairing_generation_||page_!=Page::Pairing||pairing_state_!=PairUi::Requesting||!wifi_ready_)return false;
    // This sample is not a live account dashboard: never mark owner status linked.
    auto result=show_view(spec);if(!result)return false;cancel_pairing_qa();return true;
}
void DotDockHome::render_pairing_qa(int w){
    label(content_,16,8,w-32,durable_pairing_?"Link your Dot":"Secure pairing test",24);
    label(content_,16,41,w-32,durable_pairing_?"One-time secure device link":"Synthetic only · no account data",16,muted);
    if(pairing_state_==PairUi::Offer){
        auto* qr=lv_qrcode_create(content_);lv_qrcode_set_size(qr,188);lv_qrcode_set_dark_color(qr,lv_color_black());lv_qrcode_set_light_color(qr,lv_color_white());lv_qrcode_set_quiet_zone(qr,true);lv_obj_set_pos(qr,(w-188)/2,78);
        if(lv_qrcode_update(qr,pairing_public_.data(),static_cast<uint32_t>(pairing_public_.size()))!=LV_RESULT_OK){lv_obj_delete(qr);label(content_,16,80,w-32,"Offer cannot be displayed",20,orange);}
        label(content_,16,270,w-32,durable_pairing_?"Scan pairing QR. Expires in 5 minutes.":"Scan offer on phone. Expires in 5 minutes.",16,muted,true);
    }else if(pairing_state_==PairUi::Compare){
        label(content_,16,87,w-32,"Compare both codes",20,teal,true);
        label(content_,16,132,w-32,pairing_public_,28,text,true);
        label(content_,16,185,w-32,"Only confirm if the other device displays this exact code.",16,muted,true);
        button(content_,16,240,w-32,44,"Codes match",307,this,clicked,teal);
    }else if(pairing_state_==PairUi::Active){
        label(content_,16,90,w-32,durable_pairing_?"Device linked":"Test link established",24,teal,true);
        label(content_,16,140,w-32,durable_pairing_?"Tap Talk on your DotDock home screen.":"Voice and account data remain offline.",16,muted,true);
        if(!durable_pairing_)button(content_,16,240,w-32,44,"Request test dashboard",309,this,clicked,teal);
    }else{
        const char* msg=pairing_state_==PairUi::Failed?"Test ended. Start again.":pairing_state_==PairUi::Requesting?"Waiting for test dashboard…":pairing_state_==PairUi::Confirming?"Waiting for owner confirmation…":"Preparing a secure test offer…";
        label(content_,16,115,w-32,msg,20,muted,true);
        if(pairing_state_==PairUi::Failed)button(content_,16,240,w-32,44,"Try again",306,this,clicked,teal);
    }
    button(content_,16,306,w-32,44,pairing_state_==PairUi::Active?(durable_pairing_?"Done":"End local test"):"Cancel",308,this,clicked);
}
namespace {
constexpr std::array<int,8> kScreenTimeouts{15,30,60,120,300,900,3600,0};
constexpr std::array<const char*,3> kTextSizes{"Standard","Large","Extra large"};
std::string timeout_text(int seconds) {
    if(seconds==0)return "Never";
    if(seconds<60)return std::to_string(seconds)+" sec";
    if(seconds==3600)return "1 hour";
    if(seconds%60==0)return std::to_string(seconds/60)+" min";
    return std::to_string(seconds/60)+"m "+std::to_string(seconds%60)+"s";
}
int display_pref_value(const DotDockHome::DisplayPreferences& p,DotDockHome::DisplayPreference which){
    using Preference=DotDockHome::DisplayPreference;
    if(which==Preference::Brightness)return p.brightness;
    if(which==Preference::Timeout)return p.timeout_s;
    if(which==Preference::TextSize)return p.text_size;
    if(which==Preference::IdleCategories)return p.idle_categories;
    if(which==Preference::IdleDelay)return p.idle_delay_s;
    return p.idle_cards;
}
}
void DotDockHome::set_display_preferences(std::function<DisplayPreferences()> read,
        std::function<bool(DisplayPreference,int,std::function<void(bool)>)> write,std::string build_version){
    read_display_preferences_=std::move(read);write_display_preference_=std::move(write);
    build_version_=std::move(build_version);
    pending_display_until_=0;pending_display_result_.reset();display_save_status_.clear();
    refresh_display_preferences(os::now_ms(),true);
    shown_key_.clear();if(root_)refresh();
}
int DotDockHome::reading_font_px() const {
    return display_preferences_.text_size==2?24:display_preferences_.text_size==1?20:16;
}
void DotDockHome::refresh_display_preferences(uint64_t now,bool force){
    if(!read_display_preferences_)return;
    if(!force&&!pending_display_until_&&now>=display_sample_ms_&&now-display_sample_ms_<1000)return;
    display_sample_ms_=now;
    auto current=read_display_preferences_();
    current.brightness=std::clamp(current.brightness,10,255);
    if(current.timeout_s!=0&&(current.timeout_s<15||current.timeout_s>3600))current.timeout_s=60;
    current.text_size=std::clamp(current.text_size,0,2);
    current.idle_cards=std::clamp(current.idle_cards,0,1);
    current.idle_categories=std::clamp(current.idle_categories,0,int(dotdock::IdleMask));
    if(!dotdock::valid_idle_delay(current.idle_delay_s))current.idle_delay_s=120;
    if(current.brightness!=display_preferences_.brightness||current.timeout_s!=display_preferences_.timeout_s||
       current.text_size!=display_preferences_.text_size||current.idle_cards!=display_preferences_.idle_cards||current.idle_categories!=display_preferences_.idle_categories||current.idle_delay_s!=display_preferences_.idle_delay_s){
        display_preferences_=current;idle_feed_.prune(idle_feed_.trusted_wall(now),now,current.idle_cards?unsigned(current.idle_categories):0);idle_key_.clear();shown_key_.clear();
    }
    if(pending_display_result_){
        const int outcome=pending_display_result_->load();
        if(outcome!=0){
            pending_display_until_=0;pending_display_result_.reset();
            display_save_status_=outcome>0&&display_pref_value(current,pending_display_preference_)==pending_display_value_
                                  ?"Saved on device":"Save failed. Try again.";
            shown_key_.clear();
        }else if(now>=pending_display_until_&&display_save_status_!="Saving, please wait..."){
            display_save_status_="Saving, please wait...";shown_key_.clear();
        }
    }
}
void DotDockHome::change_display_preference(DisplayPreference which,int value){
    if(!read_display_preferences_||!write_display_preference_||pending_display_until_)return;
    if((which==DisplayPreference::Brightness&&(value<10||value>255))||
       (which==DisplayPreference::Timeout&&value!=0&&(value<15||value>3600))||
       (which==DisplayPreference::TextSize&&(value<0||value>2))||
       (which==DisplayPreference::IdleCards&&(value<0||value>1))||
       (which==DisplayPreference::IdleCategories&&(value<0||value>int(dotdock::IdleMask)))||
       (which==DisplayPreference::IdleDelay&&!dotdock::valid_idle_delay(value)))return;
    if(value==display_pref_value(display_preferences_,which)&&display_save_status_!="Save failed. Try again.")return;
    auto result=std::make_shared<std::atomic<int>>(0);
    if(!write_display_preference_(which,value,[result](bool ok){result->store(ok?1:-1);}))
        display_save_status_="Could not queue save. Try again.";
    else {
        pending_display_result_=std::move(result);
        pending_display_preference_=which;pending_display_value_=value;
        pending_display_until_=os::now_ms()+5000;display_save_status_="Saving...";
    }
    shown_key_.clear();refresh();
}
void DotDockHome::action(unsigned id) {
    // Ignore a routed action while the opaque idle cover is visible. Only
    // the cover's own click dismisses it; no underlying command is replayed.
    if(idle_overlay_)return;
    idle_dismissed_=os::now_ms();
    if(id==895&&page_==Page::Home&&!native_talk_.recording()&&
       durable_voice_ui_!=DurableVoiceUi::Connecting&&durable_voice_ui_!=DurableVoiceUi::WaitingPhone&&durable_voice_ui_!=DurableVoiceUi::WaitingNative){
        page_=Page::Allowance;shown_key_.clear();refresh();return;
    }
    const auto now = fixture_now();
    // Navigating away from the visible microphone control discards recording.
    if(id==896&&native_audio_gesture_&&(native_talk_.recording()||durable_voice_ui_==DurableVoiceUi::Connecting||durable_voice_ui_==DurableVoiceUi::WaitingNative)){
        if(native_talk_.recording())native_talk_.cancel(native_audio_gesture_);else native_audio_gesture_(NativeAudioGesture::Cancel);
        durable_voice_ui_=DurableVoiceUi::Cancelling;durable_voice_until_=0;native_voice_wait_since_=0;
        if(page_==Page::Generated&&opened_app_<0)native_reply_audio_=NativeReplyAudio::Skipped;
        shown_key_.clear();refresh();return;
    }
    if(native_talk_.recording()&&id!=310)cancel_native_audio_recording();
    if(page_==Page::SoftwareUpdate&&((software_update_.busy&&!software_update_.checking)||software_update_.restarting)&&id>=100&&id<=103)return;
    if(id==305){if(open_wifi_)open_wifi_();return;}
    if(id==860&&(page_==Page::Settings||page_==Page::Home)&&read_software_update_){
        page_=Page::SoftwareUpdate;software_update_action_note_.clear();refresh_software_update(os::now_ms(),true);
        shown_key_.clear();refresh();return;
    }
    if(page_==Page::SoftwareUpdate&&id>=861&&id<=865){
        if(id==864&&((software_update_.busy&&!software_update_.checking)||software_update_.restarting))return;
        if(id==864){page_=Page::Settings;shown_key_.clear();refresh();return;}
        if(!request_software_update_)return;
        refresh_software_update(os::now_ms(),true);
        if(id==865&&software_update_.configured&&!software_update_.auto_saving&&
           (!software_update_.busy||software_update_.checking)&&!software_update_.restarting)
            software_update_action_note_=request_software_update_(software_update_.auto_enabled?SoftwareUpdateAction::AutoOff:SoftwareUpdateAction::AutoOn)?"":"Could not queue setting; try again.";
        else if(id==861&&software_update_.configured&&!software_update_.busy&&!software_update_.restarting)
            software_update_action_note_=request_software_update_(SoftwareUpdateAction::Check)?"":"Could not queue check; try again.";
        else if(id==862&&software_update_.available&&wifi_ready_&&!software_update_.busy&&!software_update_.restarting)
            software_update_action_note_=request_software_update_(SoftwareUpdateAction::Install)?"":"Could not queue install; check again.";
        else if(id==863&&(software_update_.busy||software_update_.available)&&!software_update_.restarting)
            software_update_action_note_=request_software_update_(SoftwareUpdateAction::Cancel)?"":"Update is already being finalized.";
        refresh_software_update(os::now_ms(),true);shown_key_.clear();refresh();return;
    }

    if(id==311&&page_==Page::Details&&durable_pairing_&&durable_device_link_&&unlink_ui_==UnlinkUi::None){
        page_=Page::UnlinkConfirm;shown_key_.clear();refresh();return;
    }
    if(id==312&&page_==Page::UnlinkConfirm&&unlink_ui_==UnlinkUi::None){page_=Page::Details;shown_key_.clear();refresh();return;}
    if(id==313&&page_==Page::UnlinkConfirm&&pairing_action_&&(unlink_ui_==UnlinkUi::Failed||(unlink_ui_==UnlinkUi::None&&durable_device_link_))){
        set_durable_unlink_state(UnlinkUi::Pending);
        pairing_action_(PairAction::UnlinkConfirmed,pairing_generation_);return;
    }
    if(unlink_ui_!=UnlinkUi::None||site_saving_)return;
    if(id==1000&&(page_==Page::Apps||page_==Page::Updates)){routine_return_=page_;page_=Page::Routines;shown_key_.clear();refresh();return;}
    if(id==1007&&page_==Page::Routines){page_=routine_return_;shown_key_.clear();refresh();return;}
    if(id>=1001&&id<=1006&&page_==Page::Routines){
        const Page pages[]={Page::CatchupDetail,Page::Watchtower,Page::NextDot,Page::BriefingLibrary,Page::DeliveryReceipts,Page::QuickReask};
        page_=pages[id-1001];shown_key_.clear();refresh();return;
    }
    if(id==1008&&(page_==Page::CatchupDetail||page_==Page::Watchtower||page_==Page::NextDot||page_==Page::BriefingLibrary||page_==Page::DeliveryReceipts||page_==Page::QuickReask)){page_=Page::Routines;shown_key_.clear();refresh();return;}
    if(id==1009&&page_==Page::CatchupDetail&&routine_status_visible()){daily_history_.mark_seen();shown_key_.clear();refresh();return;}
    if(id==1010&&page_==Page::BriefingLibrary){daily_history_.clear_briefs();archive_selected_=archive_observed_=0;shown_key_.clear();refresh();return;}
    if(id>=1011&&id<=1012&&page_==Page::BriefingLibrary&&routine_status_visible()){
        if(const auto* b=daily_history_.brief(id-1011)){archive_selected_=dotdock::daily_hash({b->title,b->summary});archive_observed_=b->observed_ms;daily_history_.mark_read(id-1011);
            page_=Page::BriefingRead;shown_key_.clear();refresh();return;}
    }
    if(id==1013&&page_==Page::BriefingRead){page_=Page::BriefingLibrary;archive_selected_=archive_observed_=0;shown_key_.clear();refresh();return;}
    if(id==1014&&page_==Page::QuickReask){page_=Page::Home;shown_key_.clear();refresh();return;}
    if(id==1015&&page_==Page::NextDot){page_=Page::Reminders;shown_key_.clear();refresh();return;}
    if(id==880&&page_==Page::Apps){page_=Page::ManageApps;apps_note_.clear();shown_key_.clear();refresh();return;}
    if(id==881&&page_==Page::ManageApps){page_=Page::Apps;apps_note_.clear();shown_key_.clear();refresh();return;}
    if(id>=882&&id<=885&&page_==Page::ManageApps){app_change(AppsAction::Hide,apps_hidden_^(1u<<(id-882)),{});shown_key_.clear();refresh();return;}
    if(id>=886&&id<=888&&page_==Page::ManageApps&&apps_linked_&&!saved_apps_[id-886].title.empty()){app_change(AppsAction::Remove,id-886,{});shown_key_.clear();refresh();return;}
    if(id>=890&&id<=892&&page_==Page::Apps&&apps_linked_&&!saved_apps_[id-890].title.empty()){
        clear_app_reply();opened_app_=id-890;auto& a=saved_apps_[opened_app_];
        if(app_now()&&app_now()>=a.issued&&app_now()-a.issued<86400000ULL&&!a.spec.empty()&&dotdock::public_snapshot(a.spec)&&generated_.load(a.spec)){}
        else {generated_.detach();generated_=dotdock::SceneView{};}
        page_=Page::Generated;shown_key_.clear();refresh();return;
    }
    if(id==893&&page_==Page::Generated&&apps_linked_&&!pending_app_.spec.empty()&&os::now_ms()<app_offer_until_){
        int slot=-1;for(unsigned i=0;i<saved_apps_.size();++i)if(saved_apps_[i].title==pending_app_.title){slot=i;break;}
        if(slot<0)for(unsigned i=0;i<saved_apps_.size();++i)if(saved_apps_[i].title.empty()){slot=i;break;}
        if(slot<0)apps_note_="Apps full. Remove one first.";
        else if(saved_apps_[slot].spec==pending_app_.spec&&saved_apps_[slot].issued==pending_app_.issued)apps_note_="Already saved.";
        else app_change(AppsAction::Save,static_cast<unsigned>(slot),pending_app_);
        shown_key_.clear();refresh();return;
    }
    if(id==894&&page_==Page::Generated&&apps_linked_&&opened_app_>=0){app_change(AppsAction::Remove,static_cast<unsigned>(opened_app_),{});page_=Page::Apps;clear_app_reply();shown_key_.clear();refresh();return;}
    if(id==314&&(page_==Page::Details||page_==Page::Home||page_==Page::SiteLinkReview)&&!durable_device_link_&&site_selector_){
        site_draft_="https://";site_error_.clear();
        page_=Page::SiteHelp;
        shown_key_.clear();refresh();return;
    }
    if(id==319&&page_==Page::SiteHelp&&site_selector_&&!durable_device_link_&&pairing_action_&&!pairing_origin_.empty()){page_=Page::SiteLinkReview;shown_key_.clear();refresh();return;}
    if(id==318&&page_==Page::SiteHelp&&site_selector_&&!durable_device_link_){page_=Page::SiteEntry;shown_key_.clear();refresh();return;}
    if(id==316&&page_==Page::SiteHelp){page_=Page::Details;shown_key_.clear();refresh();return;}
    if(id==315&&page_==Page::SiteEntry&&site_selector_){
        if(!pairing_qa_origin(site_draft_)||site_draft_.find("dotdock-device-link-commissioning")!=std::string::npos||site_draft_.find("dotdock-display-test-lab")!=std::string::npos){site_error_="Use https://…chatgpt.site only.";shown_key_.clear();refresh();return;}
        site_error_.clear();page_=Page::SiteReview;shown_key_.clear();refresh();return;
    }
    if(id==316&&page_==Page::SiteEntry){site_draft_.clear();site_error_.clear();page_=Page::Details;shown_key_.clear();refresh();return;}
    if(id==316&&page_==Page::SiteReview){site_error_.clear();page_=Page::SiteEntry;shown_key_.clear();refresh();return;}
    if(id==317&&page_==Page::SiteReview&&site_selector_&&!durable_device_link_&&pairing_qa_origin(site_draft_)){
        site_saving_=site_selector_(site_draft_);site_error_=site_saving_?"Saving…":"Could not queue save.";
        shown_key_.clear();refresh();return;
    }

    // These IDs are local to the display settings pages; never send a
    // device/account action from these controls.
    if(id==820&&page_==Page::Settings&&read_display_preferences_){page_=Page::DisplaySettings;display_save_status_.clear();shown_key_.clear();refresh();return;}
    if(id==821&&page_==Page::DisplaySettings){page_=Page::ScreenTimeout;shown_key_.clear();refresh();return;}
    if(id==826&&page_==Page::DisplaySettings){change_display_preference(DisplayPreference::IdleCards,!display_preferences_.idle_cards);return;}
    if(id==828&&page_==Page::DisplaySettings){page_=Page::IdleDelay;display_save_status_.clear();shown_key_.clear();refresh();return;}
    if(id>=1030&&id<1030+dotdock::idle_delays_s.size()&&page_==Page::IdleDelay){change_display_preference(DisplayPreference::IdleDelay,dotdock::idle_delays_s[id-1030]);return;}
    if(id==827&&page_==Page::DisplaySettings){page_=Page::IdleCategories;shown_key_.clear();refresh();return;}
    if(id>=1020&&id<=1026&&page_==Page::IdleCategories){change_display_preference(DisplayPreference::IdleCategories,display_preferences_.idle_categories^(1<<(id-1020)));return;}
    if(id==1027&&page_==Page::IdleCategories){page_=Page::DisplaySettings;shown_key_.clear();refresh();return;}
    if(id==822&&page_==Page::DisplaySettings){page_=Page::TextSize;shown_key_.clear();refresh();return;}
    if(id==823&&(page_==Page::ScreenTimeout||page_==Page::TextSize||page_==Page::IdleDelay)){page_=Page::DisplaySettings;shown_key_.clear();refresh();return;}
    if((id==824||id==825)&&page_==Page::DisplaySettings){
        const int value=std::clamp(display_preferences_.brightness+(id==824?-25:25),10,255);
        change_display_preference(DisplayPreference::Brightness,value);return;
    }
    if(id>=830&&id<830+kScreenTimeouts.size()&&page_==Page::ScreenTimeout){
        change_display_preference(DisplayPreference::Timeout,kScreenTimeouts[id-830]);return;
    }
    if(id>=850&&id<850+kTextSizes.size()&&page_==Page::TextSize){
        change_display_preference(DisplayPreference::TextSize,id-850);return;
    }
    if(id==310&&page_==Page::Home&&durable_pairing_&&durable_device_link_&&wifi_ready_&&pairing_action_){
        if(native_talk_.recording()){finish_native_audio_recording();refresh();return;}
        if(durable_voice_ui_==DurableVoiceUi::Connecting||durable_voice_ui_==DurableVoiceUi::WaitingPhone||(durable_voice_ui_==DurableVoiceUi::WaitingNative||durable_voice_ui_==DurableVoiceUi::Cancelling))return;
        if(native_audio_gesture_){
            const bool started=native_talk_.start(os::now_ms(),native_audio_gesture_);
            native_reply_audio_=NativeReplyAudio::None;durable_voice_ui_=started?DurableVoiceUi::Idle:DurableVoiceUi::Unavailable;
            durable_voice_until_=0;shown_key_.clear();refresh();return;
        }
        set_durable_voice_state(DurableVoiceUi::Connecting);pairing_action_(PairAction::Sample,pairing_generation_);return;
    }
    if(id==306&&pairing_action_&&wifi_ready_&&!durable_device_link_&&
       ((page_==Page::Pairing&&pairing_state_==PairUi::Failed)||
        (site_selector_?page_==Page::SiteLinkReview:(page_==Page::Details||page_==Page::Home)))){
        cancel_pairing_qa();page_=Page::Pairing;pairing_state_=PairUi::Starting;pairing_action_(PairAction::Begin,pairing_generation_);shown_key_.clear();refresh();return;
    }
    if(id==307&&page_==Page::Pairing&&pairing_state_==PairUi::Compare){pairing_state_=PairUi::Confirming;pairing_public_.clear();pairing_action_(PairAction::CompareConfirmed,pairing_generation_);shown_key_.clear();refresh();return;}
    if(id==309&&page_==Page::Pairing&&pairing_state_==PairUi::Active){pairing_state_=PairUi::Requesting;pairing_action_(PairAction::Sample,pairing_generation_);shown_key_.clear();refresh();return;}
    if(id==308&&page_==Page::Pairing){cancel_pairing_qa();page_=Page::Home;shown_key_.clear();refresh();return;}
    if (id >= 100 && id <= 103) {
        clear_app_reply();cancel_native_audio_recording();
        if(page_==Page::Pairing)cancel_pairing_qa();
        if(ptt_!=Ptt::Off&&ptt_!=Ptt::Idle)ptt_cancel();
        if(ptt_live_)clear_ptt_view();
        page_ = static_cast<Page>(id - 100);
        session_.lock();
        note_.clear();
    } else if (id == 601) page_ = Page::Work;
    else if (id == 602) page_ = Page::Blockers;
    else if (id == 606 && (page_==Page::Work||page_==Page::Completed)) page_ = Page::Completed;
    else if (id == 607 && (page_==Page::Work||page_==Page::Completed)) page_ = Page::Work;
    else if (id == 603) page_ = Page::Daily;
    else if ((id==604||id==605)&&page_==Page::ReportDetail&&report_body_){
        lv_obj_scroll_by_bounded(report_body_,0,id==604?160:-160,LV_ANIM_OFF);return;
    }
    else if (id == 304) { set_light_theme(!aurora::light); return; }
    else if (id == 640) page_ = Page::Reminders;
    else if (id == 641) page_ = Page::Actions;
    else if (id == 642) page_ = Page::MessageUpdates;
    else if ((id>=700 && id<752)||(id>=770&&id<778)) {open_item(id);return;}
    else if (id==760 && page_==Page::ItemDetail) {page_=detail_return_;activity_return_pending_=page_==Page::Work||page_==Page::Completed;detail_title_.clear();detail_id_=0;}
    else if((id==761||id==762)&&page_==Page::ItemDetail&&item_body_){lv_obj_scroll_by_bounded(item_body_,0,id==761?132:-132,LV_ANIM_OFF);return;}
    else if (id >= 610 && id < 622 && reports_visible() && id-610 < daily_reports_.size()) { report_body_=nullptr;report_index_=id-610;page_=Page::ReportDetail; }
    else if (id == 201)
        page_ = Page::Cost;
    else if (id == 203) {
        clear_app_reply();
#ifndef DOTDOCK_SYNTHETIC_DEMO
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
        if(durable_pairing_&&durable_device_link_){if(!has_linked_public_view_)return;}
        else
#endif
        generated_.load(local_workshop_sample);
#endif
        page_ = Page::Generated;
    } else if (id == 202) {
        page_ = Page::Timer;
        if (!timer_until_) timer_until_ = os::now_ms() + 5 * 60 * 1000;
    } else if (id == 211)
        grams_ = std::min(grams_ + 25u, 5000u);
    else if (id == 212)
        grams_ = grams_ > 25 ? grams_ - 25 : 0;
    else if (id == 213 && page_==Page::Timer) {
        timer_until_ = timer_until_ ? 0 : os::now_ms() + 5 * 60 * 1000;refresh();return;
    }
    else if (id == 301) {
        profile_ = (profile_ + 1) % 4;
    } else if (id == 302) {
        set_identity(name_ == "Dot" ? "Atlas" : "Dot", accent_);
    } else if (id == 303)
        page_ = Page::Details;
    else if (id == 401) {
        page_ = Page::Home;
        session_.reveal(now);
    } else if (id == 2) {
        listening_until_ = 0;
        page_ = Page::Home;
    } else if (id == 501 || (id == 1 && ptt_ != Ptt::Off)) {
        ptt_action();
    } else if (id == 1) {
        if(status_linked_)return;
#ifdef DOTDOCK_SYNTHETIC_DEMO
        const auto state = session_.state();
        if (listening_until_)
            listening_until_ = os::now_ms();
        else if (state == dotdock::State::Confirm) {
            auto body = session_.confirm(now);
            if (body) {
                const auto accepted = to_json(Value(
                    Map{{"request_id", "demo-" + std::to_string(sequence_)}, {"state", "queued"}}));
                session_.accepted(202, accepted, now);
                queued_at_ = now;
            }
        } else if (state == dotdock::State::Ready && !session_.visible(now))
            session_.reveal(now);
        else
            begin_sample();
#endif
    }
    shown_key_.clear();
    refresh();
}
void DotDockHome::refresh() {
    if(ptt_live_&&ptt_view_until_&&os::now_ms()>=ptt_view_until_){if(ptt_==Ptt::Idle)clear_ptt_view();else ptt_cancel();}
    if (!root_) return;
    const auto ms = os::now_ms();
    if(app_offer_until_&&ms>=app_offer_until_){clear_app_reply();if(page_==Page::Generated){generated_.detach();generated_=dotdock::SceneView{};page_=Page::Apps;}shown_key_.clear();}
    if(opened_app_>=0&&page_==Page::Generated&&!saved_apps_[opened_app_].spec.empty()&&app_now()&&app_now()>=saved_apps_[opened_app_].issued+86400000ULL){
        generated_.detach();generated_=dotdock::SceneView{};saved_apps_[opened_app_].spec.clear();shown_key_.clear();
    }
    if(read_display_preferences_&&(pending_display_until_||page_==Page::Home||page_==Page::Settings||page_==Page::DisplaySettings||
       page_==Page::ScreenTimeout||page_==Page::TextSize||page_==Page::IdleCategories||page_==Page::IdleDelay))refresh_display_preferences(ms);
    if(page_==Page::SoftwareUpdate||page_==Page::Home)refresh_software_update(ms);
    if(timer_until_&&ms>=timer_until_)timer_until_=0;
    const bool wifi_now=wifi_connected_&&wifi_connected_();
    if(wifi_ready_!=wifi_now){wifi_ready_=wifi_now;shown_key_.clear();
        if(!wifi_now){cancel_native_audio_recording();idle_feed_.clear();idle_key_.clear();}
        if(!wifi_now&&page_==Page::Pairing){cancel_pairing_qa();page_=Page::Home;}
    }
    if(native_talk_.expired(ms))finish_native_audio_recording();
    if(durable_voice_ui_==DurableVoiceUi::WaitingNative&&native_voice_wait_since_&&ms>=native_voice_wait_since_+30000&&!native_voice_slow_){native_voice_slow_=true;shown_key_.clear();}
    if(durable_voice_until_&&ms>=durable_voice_until_){durable_voice_until_=0;if(native_audio_gesture_&&durable_voice_ui_==DurableVoiceUi::Connecting){native_audio_gesture_(NativeAudioGesture::Cancel);durable_voice_ui_=DurableVoiceUi::Cancelling;}else durable_voice_ui_=DurableVoiceUi::Unavailable;shown_key_.clear();}
    if(daily_history_.prune(ms))shown_key_.clear();
    if(status_linked_&&status_until_&&ms>=status_until_){clear_daily_history(true);status_until_=0;detail_title_.clear();detail_id_=0;work_items_.clear();completed_items_.clear();completed_available_=false;daily_reports_.clear();reminders_.clear();actions_.clear();work_available_=reports_available_=reminders_available_=actions_available_=false;usage_.clear();shown_key_.clear();}
    const auto now = fixture_now();
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if (listening_until_ && ms >= listening_until_) {
        listening_until_ = 0;
        auto result = session_.prepare("demo-" + std::to_string(++sequence_),
                                       "Show a sample workshop brief", now);
        if (!result) note_ = "Give me a moment, then try again.";
    }
    session_.tick(now);
    if (session_.state() == dotdock::State::Queued && now - queued_at_ >= 2) {
        if (profile_ == 1)
            session_.offline();
        else if (profile_ == 2)
            session_.tick(queued_at_ + 61);
        else {
            auto envelope = Value(Map{
                {"version", 1},
                {"next_cursor", std::to_string(sequence_)},
                {"items",
                 List{Value(Map{
                     {"id", "card-" + std::to_string(sequence_)},
                     {"request_id", "demo-" + std::to_string(sequence_)},
                     {"kind", "reply"},
                     {"created_at", dotdock::utc_string(queued_at_)},
                     {"expires_at", dotdock::utc_string(now + 120)},
                     {"privacy", "private"},
                     {"title", "Workshop at a glance"},
                     {"blocks",
                      List{Value(Map{{"kind", "status"}, {"label", "Printer"}, {"value", "68%"}}),
                           Value(Map{{"kind", "text"},
                                     {"label", "Next up"},
                                     {"value", "Check calibration"}})}}})}}});
            session_.inbox(to_json(envelope), now);
            if (profile_ == 3) session_.tick(now + 121);
        }
    }
    char time[24];
    const auto mins = 9 * 60 + 41 + ms / 60000;
    std::snprintf(time, sizeof(time), "%llu:%02llu",
                  static_cast<unsigned long long>((mins / 60) % 12 ? (mins / 60) % 12 : 12),
                  static_cast<unsigned long long>(mins % 60));
    if(!host_clock_){lv_label_set_text(clock_, time);lv_label_set_text(date_, "WED, DEC 23");}
#endif
    refresh_header(ms);
    const bool visible = session_.visible(now) != nullptr;
    const std::string key = std::to_string(int(page_)) + ":" +
                            std::to_string(int(session_.state())) + ":" + std::to_string(visible) +
                            ":" + std::to_string(bool(listening_until_)) + ":" +
                            std::to_string(profile_) + ":" + std::to_string(grams_) + ":" + note_ +
                            ":" + std::string("timer") + ":"+std::to_string(int(ptt_))+":"+ptt_transcript_+":"+std::to_string(ptt_error_) +
                            ":native:"+std::to_string(native_talk_.recording())+":"+std::to_string(int(durable_voice_ui_))+":"+std::to_string(native_voice_slow_)+":"+std::to_string(int(native_reply_audio_)) +
                            (page_==Page::NextDot?":"+std::to_string(app_now()/60000):"")+
                            ((page_ == Page::Home && session_.state() == dotdock::State::Idle && !listening_until_)||page_==Page::Allowance ? ":"+usage_.render_key(ms) : "")+
                            (page_==Page::Allowance?":"+std::to_string(usage_.observed_age_seconds(ms)/60)+":"+std::to_string(usage_.remaining_reset_seconds(ms)/60):"");
    if (key != shown_key_) {
        shown_key_ = key;
        render();
    }
    refresh_idle_cards(ms);
    // Keep the timer button alive across second ticks; only the number
    // and start/stop label change, preserving a press that spans a tick.
    if(page_==Page::Timer&&timer_value_&&timer_button_label_){
        const auto remain=timer_until_>ms?(timer_until_-ms+999)/1000:0;
        if(remain!=timer_last_seconds_){char value[24];std::snprintf(value,sizeof(value),"%02llu:%02llu",static_cast<unsigned long long>(remain/60),static_cast<unsigned long long>(remain%60));lv_label_set_text(timer_value_,value);timer_last_seconds_=remain;}
        const bool running=timer_until_!=0;if(running!=timer_last_running_){lv_label_set_text(timer_button_label_,running?"Stop timer":"Start five minutes");timer_last_running_=running;}
    }
    if (halo_&&!idle_overlay_) {const int opa=100+(ms/40)%100;if(opa!=halo_opa_){lv_obj_set_style_border_opa(halo_,static_cast<lv_opa_t>(opa),0);halo_opa_=opa;}}
    if (eye_left_ && eye_right_&&!idle_overlay_) {
        const int h=(ms%5000>4800)?3:7;
        if(h!=avatar_eye_height_){lv_obj_set_height(eye_left_,h);lv_obj_set_height(eye_right_,h);avatar_eye_height_=h;}
    }
}

void DotDockHome::refresh_header(uint64_t now) {
    if(!usage_label_ || !usage_fill_) return;
#ifdef DOTDOCK_APPLIANCE_DURABLE
    // Network reachability and owner/voice pairing are different states.
    // The compact badge shows Wi-Fi when the device is online but unlinked.
    if(ptt_badge_){
        const char* badge=!wifi_ready_?"Offline":status_linked_?"Live":durable_device_link_?"Linked":"Wi-Fi";
        if(std::string_view(lv_label_get_text(ptt_badge_))!=badge)lv_label_set_text(ptt_badge_,badge);
        const auto color=aurora::rgb(wifi_ready_&&(status_linked_||durable_device_link_)?teal:muted);
        if(!lv_color_eq(lv_obj_get_style_text_color(ptt_badge_,LV_PART_MAIN),color))lv_obj_set_style_text_color(ptt_badge_,color,0);
    }
#endif
    bool fresh=false, cached=false, low=false; unsigned pct=0; std::string title="Usage not linked";
#if defined(DOTDOCK_SYNTHETIC_DEMO) || defined(DOTDOCK_APPLIANCE_DURABLE)
    if(status_linked_
#ifdef DOTDOCK_SYNTHETIC_DEMO
       ||!ptt_live_
#endif
    ) {
        const auto state=usage_.state(now);
        if(state==dotdock::UsageGlance::State::Fresh) { fresh=true; pct=usage_.percent(); low=pct<=15; title=(usage_.label()=="Work/Codex weekly"?"Work/Codex ":"Codex ")+std::to_string(pct)+"%"+(status_linked_?" left":" / demo"); }
        else if(state==dotdock::UsageGlance::State::Stale) {
            if(usage_.reset_elapsed(now)) title="Usage refresh needed";
            else if(status_linked_){cached=true;pct=usage_.percent();title=(usage_.label()=="Work/Codex weekly"?"Work/Codex ":"Codex ")+std::to_string(pct)+"% "+std::to_string(usage_.observed_age_seconds(now)/60)+"m ago";}
            else title="Usage stale / demo";
        }
        else title="Usage unavailable";
    }
#endif
    if(title!=header_usage_text_){lv_label_set_text(usage_label_,title.c_str());header_usage_text_=title;}
    const int style=int(pct)|(int(fresh)<<8)|(int(cached)<<9)|(int(low)<<10)|(int(aurora::light)<<11);
    if(style!=header_usage_style_){
        lv_obj_set_style_text_color(usage_label_,aurora::rgb(low?orange:muted),0);
        if((fresh||cached)&&pct>0){lv_obj_remove_flag(usage_fill_,LV_OBJ_FLAG_HIDDEN);lv_obj_set_width(usage_fill_,std::max(1,(width_-218)*int(pct)/100));lv_obj_set_style_bg_color(usage_fill_,aurora::rgb(cached?muted:low?orange:teal),0);}
        else lv_obj_add_flag(usage_fill_,LV_OBJ_FLAG_HIDDEN);
        header_usage_style_=style;
    }
#if defined(DOTDOCK_SYNTHETIC_DEMO) || defined(DOTDOCK_APPLIANCE_DURABLE)
    const int attention=quiet_signal().count>0;
#else
    const int attention=0;
#endif
    if(attention!=header_attention_){if(attention)lv_obj_remove_flag(blocker_dot_,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(blocker_dot_,LV_OBJ_FLAG_HIDDEN);header_attention_=attention;}
}
bool DotDockHome::work_visible() const { return work_available_ && (work_demo_ ? !ptt_live_&&!status_linked_ : status_linked_); }
bool DotDockHome::completed_visible() const {return completed_available_&&(completed_demo_?!ptt_live_&&!status_linked_:status_linked_);}
unsigned DotDockHome::work_count(bool blockers) const { return work_visible()?static_cast<unsigned>(std::count_if(work_items_.begin(),work_items_.end(),[&](const WorkEntry& e){return e.blocked==blockers;})):0; }
bool DotDockHome::set_work_snapshot(std::vector<WorkEntry> entries,bool synthetic) {
    if(entries.size()>12 || (synthetic && (ptt_live_||status_linked_)) || (!synthetic && !status_linked_))return false;
    const auto safe=[](const std::string& value,size_t max) {
        if(value.empty()||value.size()>max)return false;
        for(size_t i=0;i<value.size();){unsigned char c=value[i];if(c<32||c==127)return false;if(c<128){++i;continue;}size_t bad=0,n=json_detail::utf8_sequence(value,i,&bad);if(!n)return false;i+=n;}return true;
    };
    for(const auto& e:entries)if(!safe(e.title,64)||!safe(e.detail,140))return false;
    work_items_=std::move(entries);work_available_=true;work_demo_=synthetic;shown_key_.clear();if(root_)refresh();return true;
}
void DotDockHome::clear_work_snapshot(){work_items_.clear();work_available_=false;shown_key_.clear();if(root_)refresh();}
void DotDockHome::render_work_summary(int w) {
    const bool available=work_visible();
    const auto active=work_count(false),waiting=needs_count();
    const bool daily=reports_visible()&&!daily_reports_.empty();
    const Reminder* urgent=nullptr;if(reminders_visible())for(const auto& r:reminders_)if(r.urgency==2){urgent=&r;break;}
    const bool update_banner=software_update_.banner;
    if(update_banner)button(content_,14,4,w-28,44,"New update available  >",860,this,clicked,teal);
    auto* hero=button(content_,14,update_banner?52:4,w-28,update_banner?72:120,"",urgent?640:603,this,clicked,urgent?0x3A3028:0x202F31);
    lv_obj_set_style_radius(hero,20,0);
    std::string topic=brief_hour_<12?"Morning brief":brief_hour_>=17?"Evening brief":"Daily brief";
    if(daily) {
        std::string source=daily_reports_.front().title;
        for(auto& c:source)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        if(source.find("morning")!=std::string::npos)topic="Morning brief";
        else if(source.find("evening")!=std::string::npos)topic="Evening brief";
    }
    auto* title=label(hero,14,update_banner?5:13,w-125,urgent?"Reminder due":topic,update_banner?20:24,urgent?orange:text);
    lv_label_set_long_mode(title,LV_LABEL_LONG_DOT);
    data_label(hero,14,update_banner?32:48,w-125,urgent?urgent->title:daily?daily_reports_.front().summary:"Reports not synced",
        compact_body_font_px(),urgent?orange:muted,update_banner?1:2);
    avatar(hero,w-103,update_banner?1:24,waiting>0,status_linked_||ptt_live_);
    if(!update_banner)label(hero,w-51,90,22,">",20,urgent?orange:teal,true);
    auto* work=button(content_,14,132,w-28,87,"",601,this,clicked,surface);
    label(work,14,8,w-122,"ACTIVE WORK",16,teal);
    auto* count=label(work,w-119,8,76,available?std::to_string(active)+" active":"",16,muted);
    lv_obj_set_style_text_align(count,LV_TEXT_ALIGN_RIGHT,0);
    unsigned previewed=0;
    if(available)for(const auto& e:work_items_)if(!e.blocked&&previewed<2){
        const bool more=previewed==1&&active>2;
        const int y=31+25*previewed;
        if(previewed)box(work,14,y-1,w-56,1,line,0);
        box(work,14,y+8,6,6,teal,3);
        data_label(work,27,y,w-(more?113:70),e.title,compact_body_font_px(),text);
        if(more){auto* n=label(work,w-83,y,42,"+"+std::to_string(active-2),16,teal);
            lv_obj_set_style_text_align(n,LV_TEXT_ALIGN_RIGHT,0);}
        ++previewed;
    }
    if(!previewed)data_label(work,14,34,w-57,available?"All caught up":"Activity not synced",compact_body_font_px(),text);
    const auto quiet=quiet_signal();
    const bool alert=quiet.available()&&quiet.count>0;
    auto* blocked=button(content_,14,226,w-28,60,"",602,this,clicked,alert?0x3A3028:surface);
    label(blocked,14,6,w-95,"Needs you",20,alert?orange:teal);
    std::string sub=quiet_caption(false);
    data_label(blocked,14,32,w-96,sub,compact_body_font_px(),muted);
    label(blocked,w-56,20,28,">",24,alert?orange:teal,true);
    const bool canTalk=session_.state()!=dotdock::State::Unpaired&&(!status_linked_||ptt_live_);
    const bool needWifi=open_wifi_&&!wifi_ready_;
    const bool linkedVoice=durable_pairing_&&durable_device_link_&&wifi_ready_;
    const bool recording=linkedVoice&&native_talk_.recording();
    const bool voiceBusy=linkedVoice&&(durable_voice_ui_==DurableVoiceUi::Connecting||durable_voice_ui_==DurableVoiceUi::WaitingPhone||(durable_voice_ui_==DurableVoiceUi::WaitingNative||durable_voice_ui_==DurableVoiceUi::Cancelling));
    const bool voiceRetry=linkedVoice&&(durable_voice_ui_==DurableVoiceUi::Unavailable||durable_voice_ui_==DurableVoiceUi::TimedOut||durable_voice_ui_==DurableVoiceUi::RelayFailed);
    const bool cancellable=linkedVoice&&native_audio_gesture_&&(durable_voice_ui_==DurableVoiceUi::Connecting||durable_voice_ui_==DurableVoiceUi::WaitingNative);
    const std::string voiceText=durable_voice_ui_==DurableVoiceUi::RelayFailed?"Relay failed":durable_voice_ui_==DurableVoiceUi::Cancelling?"Cancelling…":recording?"Stop recording":durable_voice_ui_==DurableVoiceUi::Connecting?"Sending…":durable_voice_ui_==DurableVoiceUi::WaitingPhone?"Use phone audio":durable_voice_ui_==DurableVoiceUi::WaitingNative?(native_voice_progress_==NativeVoiceProgress::Processing?(native_voice_slow_?"Still thinking…":"Thinking…"):native_voice_progress_==NativeVoiceProgress::Failed?"Relay failed":native_voice_slow_?"Dot taking longer":"Waiting for Dot…"):durable_voice_ui_==DurableVoiceUi::Unavailable?"Voice unavailable":durable_voice_ui_==DurableVoiceUi::TimedOut?"Voice timed out":native_audio_gesture_?"Push to talk":"Talk to "+name_;
    const bool canPair=pairing_action_&&wifi_ready_&&!canTalk&&!status_linked_&&!linkedVoice;
#ifdef DOTDOCK_APPLIANCE_DURABLE
    const bool needsSecureSetup=wifi_ready_&&!pairing_action_&&!canTalk&&!status_linked_&&!linkedVoice;
#else
    const bool needsSecureSetup=false;
#endif
    auto* ask=button(content_,14,300,recording?w-114:w-28,49,"",needWifi?305:cancellable?896:linkedVoice?310:canPair?(durable_pairing_&&site_selector_?314:306):needsSecureSetup?(site_selector_?314:303):1,this,clicked,recording?0xDDA06A:voiceRetry?0xDDA06A:voiceBusy?surface:needsSecureSetup?surface:needWifi||canTalk||canPair||linkedVoice?teal:0x4A515A);
    lv_obj_set_style_radius(ask,23,0);
    label(ask,recording?6:needWifi||canPair||needsSecureSetup?16:53,cancellable?2:8,recording?w-126:needWifi||canPair||needsSecureSetup?w-60:w-90,needWifi?"Set up Wi-Fi":linkedVoice?voiceText:canPair?(durable_pairing_?"Link your Dot":"Test secure link"):needsSecureSetup?(site_selector_?"Choose account Site":"Dot setup required"):canTalk?"Talk to "+name_:status_linked_?"Voice offline":"Link your Dot",(needsSecureSetup||(linkedVoice&&(voiceRetry||voiceBusy)))?20:24,voiceBusy||needsSecureSetup?muted:needWifi||canTalk||canPair||linkedVoice?bg:muted,true);
    if(!needWifi){
        if(recording)button(content_,w-94,300,80,49,"Cancel",896,this,clicked,surface);
        else if(cancellable)label(ask,53,27,w-90,"Tap to cancel",14,muted,true);
        else if(canTalk||linkedVoice)mic(ask,24,10);
        else if(!canPair&&!needsSecureSetup)lv_obj_add_state(ask,LV_STATE_DISABLED);
        if(voiceBusy&&!cancellable)lv_obj_add_state(ask,LV_STATE_DISABLED);
    }
}
void DotDockHome::render_activity(int w,bool completed) {
    const bool available=completed?completed_visible():work_visible();
    const bool demo=available&&(completed?completed_demo_:work_demo_);
    label(content_,16,9,w-32,"Activity",24);
    if(demo)label(content_,w-88,15,72,"Demo",16,muted,true);
    const int tab=(w-40)/2;
    // Use a genuine tab control, not color alone: the selected tab is underlined.
    auto* current=button(content_,16,45,tab,38,"In progress",607,this,clicked,completed?surface:0x314441);
    auto* done=button(content_,24+tab,45,tab,38,"Completed",606,this,clicked,completed?0x314441:surface);
    auto* selected=completed?done:current;box(selected,12,34,tab-24,2,teal,1);
    const unsigned count=completed?static_cast<unsigned>(completed_items_.size()):work_count(true)+work_count(false);
    if(!available||!count) {
        auto* card=box(content_,16,96,w-32,116,surface);
        label(card,14,14,w-60,available?(completed?"No recent completions":"All caught up"):"Not synced",20);
        label(card,14,54,w-60,available?(completed?"Finished items will appear here.":"No projects currently in progress."):(completed?"Completed history has not been shared.":"Activity feed is not connected."),16,muted);
        return;
    }
    auto* list=box(content_,16,91,w-32,257,bg,0);activity_list_=list;activity_rendered_page_=page_;
    lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);
    lv_obj_remove_flag(list,LV_OBJ_FLAG_SCROLL_MOMENTUM);lv_obj_remove_flag(list,LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scrollbar_mode(list,LV_SCROLLBAR_MODE_ON);
    lv_obj_set_style_width(list,3,LV_PART_SCROLLBAR);lv_obj_set_style_bg_color(list,aurora::rgb(teal),LV_PART_SCROLLBAR);lv_obj_set_style_bg_opa(list,LV_OPA_COVER,LV_PART_SCROLLBAR);
    int y=0;
    auto heading=[&](const std::string& title,unsigned count,uint32_t colour){
        label(list,4,y,w-76,title+"  "+std::to_string(count),16,colour);
        y+=25;
    };
    auto row=[&](const std::string& title,const std::string& detail,unsigned id,bool needs,bool finished){
        auto* card=button(list,0,y,w-38,72,"",id,this,clicked,needs?0x3A3028:surface);
        // A filled alert with a horizontal mark, outlined in-progress circle, and
        // a check for completed; section headers distinguish statuses without color.
        if(needs){box(card,12,12,13,13,orange,7);box(card,15,18,7,2,0x3A3028,1);}
        else if(finished){auto* check=label(card,9,8,22,LV_SYMBOL_OK,16,teal,true);
            lv_obj_set_style_text_font(check,&lv_font_montserrat_16,0);}
        else {auto* ring=box(card,12,12,13,13,surface,7);
            lv_obj_set_style_border_width(ring,2,0);lv_obj_set_style_border_color(ring,aurora::rgb(teal),0);}
        data_label(card,34,7,w-101,title,compact_title_font_px(),text);
        data_label(card,34,37,w-112,detail,compact_body_font_px(),needs?orange:muted);
        label(card,w-63,22,21,">",20,muted,true);
        y+=79;
    };
    if(completed){
        heading("Recently finished",count,teal);
        for(unsigned i=0;i<completed_items_.size();++i){const auto& e=completed_items_[i];row(e.title,e.detail,770+i,false,true);}
    }else{
        const unsigned needs=work_count(true),active=work_count(false);
        if(needs){heading("Needs attention",needs,orange);
            for(unsigned i=0;i<work_items_.size();++i){const auto& e=work_items_[i];if(e.blocked)row(e.title,e.detail,700+i,true,false);}}
        if(active){heading("In progress",active,teal);
            for(unsigned i=0;i<work_items_.size();++i){const auto& e=work_items_[i];if(!e.blocked)row(e.title,e.detail,700+i,false,false);}}
    }
    lv_obj_update_layout(list);
    if(lv_obj_get_scroll_bottom(list)<=0)lv_obj_set_scrollbar_mode(list,LV_SCROLLBAR_MODE_OFF);
    // Up to 12 current or 8 completed rows; preserve reading position on status
    // refresh and clamp on shrink instead of jumping to top every 30 seconds.
    if(activity_restore_y_>0)lv_obj_scroll_to_y(list,activity_restore_y_,LV_ANIM_OFF);
}

void DotDockHome::avatar(lv_obj_t* parent,int x,int y,bool attention,bool connected) {
    // Restore the original rounded instrument robot. Its signature teal colors stay
    // the same in either blue Aurora mode, independent from dashboard palette.
    auto* frame=box(parent,x,y,64,70,0x182626,22);
    lv_obj_set_style_border_width(frame,1,0);
    lv_obj_set_style_border_color(frame,lv_color_hex(connected?0x41605D:0x293B39),0);
    auto* dome=box(frame,7,10,51,44,0x365251,17);
    box(dome,5,9,41,23,0x111E20,10);
    eye_left_=box(dome,10,14,11,9,0x75C4BA,5);
    eye_right_=box(dome,28,14,11,9,0x75C4BA,5);
    box(dome,21,32,9,3,0x89BBB2,1);
    box(frame,27,3,8,8,attention?0xDD9868:0x75C4BA,4);
    box(frame,16,60,33,4,connected?0x75C4BA:0x354846,2);
}
bool DotDockHome::reports_visible() const {return reports_available_&&(reports_demo_?!ptt_live_&&!status_linked_:status_linked_);}
bool DotDockHome::set_daily_reports(std::vector<DailyReport> entries,bool synthetic){
    if(entries.size()>12||(synthetic&&(ptt_live_||status_linked_))||(!synthetic&&!status_linked_))return false;
    const auto valid=[](const std::string& v,size_t max){if(v.empty()||v.size()>max)return false;for(size_t i=0;i<v.size();){unsigned char c=v[i];if(c<32||c==127)return false;if(c<128){++i;continue;}size_t bad=0,n=json_detail::utf8_sequence(v,i,&bad);if(!n)return false;i+=n;}return true;};
    for(const auto& r:entries)if(!valid(r.title,64)||!valid(r.summary,140)||!valid(r.detail,1024))return false;
    daily_reports_=std::move(entries);reports_demo_=synthetic;reports_available_=true;report_index_=0;shown_key_.clear();if(root_)refresh();return true;
}
void DotDockHome::clear_daily_reports(){daily_reports_.clear();reports_available_=false;report_index_=0;shown_key_.clear();if(root_)refresh();}
void DotDockHome::render_daily(int w,bool detail) {
    const bool available=reports_visible();
    if(detail&&available&&report_index_<daily_reports_.size()) {
        const auto& report=daily_reports_[report_index_];label(content_,16,9,w-32,report.title,24);
        label(content_,16,46,w-32,reports_demo_?"Demo report / swipe to read":"Daily report / swipe to read",16,muted);
        auto* body=box(content_,16,77,w-32,219,surface,14);
        report_body_=body;report_rendered_title_=report.title;
        lv_obj_add_flag(body,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(body,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(body,LV_OBJ_FLAG_SCROLL_MOMENTUM);lv_obj_remove_flag(body,LV_OBJ_FLAG_SCROLL_ELASTIC);
        lv_obj_set_scroll_dir(body,LV_DIR_VER);
        lv_obj_set_scrollbar_mode(body,LV_SCROLLBAR_MODE_ON);
        lv_obj_set_style_width(body,4,LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_color(body,aurora::rgb(teal),LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_opa(body,LV_OPA_COVER,LV_PART_SCROLLBAR);
        auto* summary=label(body,13,12,w-66,report.summary,reading_font_px(),teal);
        lv_label_set_long_mode(summary,LV_LABEL_LONG_WRAP);lv_obj_set_height(summary,LV_SIZE_CONTENT);
        lv_obj_update_layout(summary);
        auto* detail_text=label(body,13,24+lv_obj_get_height(summary),w-66,report.detail,reading_font_px(),text);
        lv_label_set_long_mode(detail_text,LV_LABEL_LONG_WRAP);lv_obj_set_height(detail_text,LV_SIZE_CONTENT);
        lv_obj_update_layout(detail_text);
        // An invisible end spacer keeps the final line above the rounded card edge.
        auto* end=box(body,13,lv_obj_get_y(detail_text)+lv_obj_get_height(detail_text),1,12,surface,0);
        lv_obj_set_style_bg_opa(end,LV_OPA_TRANSP,0);
        lv_obj_update_layout(body);
        if(report_restore_y_>0)lv_obj_scroll_to_y(body,report_restore_y_,LV_ANIM_OFF);
        auto* back=button(content_,16,307,90,42,"Back",603,this,clicked);
        auto* prev=button(content_,112,307,90,42,"Earlier",604,this,clicked);
        auto* next=button(content_,208,307,w-224,42,"More",605,this,clicked);
        // Always show paired controls for discoverability; they clamp at either end.
        if(aurora::light)for(auto* b:{back,prev,next}){
            lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_border_color(b,lv_color_hex(aurora::outline(surface)),0);lv_obj_set_style_border_post(b,true,0);
        }
        return;
    }
    label(content_,16,9,w-32,"Daily reports",24);label(content_,16,44,w-32,available?(reports_demo_?"Example reports / demo":std::to_string(daily_reports_.size())+" reports"):"Reports not synced",16,muted);
    if(!available||daily_reports_.empty()){auto* empty=box(content_,16,85,w-32,105,surface);label(empty,14,14,w-60,available?"Nothing new today":"Not connected",20);label(empty,14,52,w-60,available?"Reports appear as your Dot prepares them.":"Link to see your briefings here.",16,muted);return;}
    auto* list=box(content_,16,78,w-32,270,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);
    int y=0;unsigned i=0;for(const auto& report:daily_reports_){auto* card=button(list,0,y,w-32,72,"",610+i++,this,clicked);data_label(card,13,8,w-98,report.title,compact_title_font_px(),text);data_label(card,13,41,w-98,report.summary,compact_body_font_px(),muted);label(card,w-76,23,35,">",24,muted,true);y+=80;}
}


bool DotDockHome::attention_visible() const {return reminders_visible()&&actions_visible();}
bool DotDockHome::reminders_visible() const {return reminders_available_&&(attention_demo_?!ptt_live_&&!status_linked_:status_linked_);}
bool DotDockHome::actions_visible() const {return actions_available_&&(attention_demo_?!ptt_live_&&!status_linked_:status_linked_);}
unsigned DotDockHome::action_due_count() const {return actions_visible()?static_cast<unsigned>(std::count_if(actions_.begin(),actions_.end(),[](const ActionItem& x){return x.due;})):0;}
unsigned DotDockHome::imminent_count() const {return reminders_visible()?static_cast<unsigned>(std::count_if(reminders_.begin(),reminders_.end(),[](const Reminder& x){return x.urgency==2;})):0;}
unsigned DotDockHome::needs_count() const {return work_count(true)+action_due_count()+imminent_count();}
bool DotDockHome::set_attention_snapshot(std::vector<Reminder> reminders,std::vector<ActionItem> actions,bool synthetic){
 if(reminders.size()>12||actions.size()>12||(synthetic&&(ptt_live_||status_linked_))||(!synthetic&&!status_linked_))return false;
 const auto safe=[](const std::string& v,size_t max){if(v.empty()||v.size()>max)return false;for(size_t i=0;i<v.size();){unsigned char c=v[i];if(c<32||c==127)return false;if(c<128){++i;continue;}size_t bad=0,n=json_detail::utf8_sequence(v,i,&bad);if(!n)return false;i+=n;}return true;};
 for(const auto& r:reminders)if(!safe(r.title,64)||!safe(r.when,80)||r.urgency>2)return false;
 for(const auto& a:actions)if(!safe(a.title,64)||!safe(a.detail,140))return false;
 std::stable_sort(reminders.begin(),reminders.end(),[](const Reminder& a,const Reminder& b){return a.urgency>b.urgency;});
 std::stable_sort(actions.begin(),actions.end(),[](const ActionItem& a,const ActionItem& b){return a.due>b.due;});
 reminders_=std::move(reminders);actions_=std::move(actions);attention_demo_=synthetic;reminders_available_=actions_available_=true;shown_key_.clear();if(root_)refresh();return true;
}
void DotDockHome::clear_attention_snapshot(){reminders_.clear();actions_.clear();reminders_available_=actions_available_=false;shown_key_.clear();if(root_)refresh();}
void DotDockHome::set_attention_demo(unsigned mode){
#ifdef DOTDOCK_SYNTHETIC_DEMO
 if(ptt_live_||status_linked_)return;
 if(mode==3){clear_attention_snapshot();return;}
 if(mode==2){set_attention_snapshot({}, {}, true);return;}
 set_attention_snapshot({{"Water the plants",mode==1?"Due now":"Today, 6 PM",mode==1?2u:1u},{"Check printer supplies","Tomorrow, 9 AM",0}},{{"Choose a print color","Needed today",true},{"Review weekly notes","No due date",false},{"Check spare nozzles","Later this week",false}},true);
#else
 (void)mode;
#endif
}
void DotDockHome::render_catchup(int w){
 const bool att=attention_visible(),work=work_visible(),connected=attention_any_visible()||work;
 label(content_,16,9,w-32,"Catch up",24);label(content_,16,44,w-32,connected?(attention_demo_||work_demo_?"Example inbox / demo":"Your items and updates"):"Inbox not synced",16,muted);
 auto* list=box(content_,16,75,w-32,276,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);
 auto row=[&](int y,const char* title,const std::string& sub,unsigned id,bool alert){auto* card=button(list,0,y,w-32,62,"",id,this,clicked,alert?0x3A3028:surface);box(card,12,13,8,8,alert?orange:teal,4);data_label(card,28,5,w-108,title,compact_title_font_px(),alert?orange:text);data_label(card,28,34,w-108,sub,compact_body_font_px(),muted);label(card,w-75,16,34,">",24,muted,true);};
 row(0,"Dot routines","Catch-up, briefings and next check",1000,false);
 row(68,"Needs you",connected?(std::to_string(needs_count())+(att&&work?"":"+")+(needs_count()==1&&att&&work?" item needs attention":" items need attention")):"Not synced",602,needs_count()>0);
 row(136,"Reminders",reminders_visible()?std::to_string(reminders_.size())+" scheduled"+(imminent_count()?" / due now":""):"Not synced",640,imminent_count()>0);
 row(204,"Action items",actions_visible()?std::to_string(actions_.size())+" open / "+std::to_string(action_due_count())+" due":"Not synced",641,action_due_count()>0);
 row(272,"Updates",session_.state()==dotdock::State::Ready?"1 unread update":"No new replies",642,false);
}
void DotDockHome::clear_daily_history(bool expired){
 if(expired)daily_history_.expire();else daily_history_.clear();
 archive_selected_=archive_observed_=0;routine_has_snapshot_=false;
 if(page_==Page::BriefingRead)page_=Page::BriefingLibrary;
}
bool DotDockHome::routine_status_visible() const {
 return routine_has_snapshot_&&durable_device_link_&&status_linked_&&status_until_>os::now_ms()&&unlink_ui_==UnlinkUi::None;
}
void DotDockHome::render_routines(int w){
 const bool live=routine_status_visible();
 const auto heading=[&](const char* title,const char* sub){label(content_,16,9,w-32,title,24);label(content_,16,44,w-32,sub,14,muted);};
 const auto back=[&](unsigned id=1008){button(content_,16,306,w-32,46,"Back",id,this,clicked);};
 const auto blurb=[&](int y,const std::string& t,const std::string& d){auto* b=box(content_,16,y,w-32,130,surface);label(b,12,8,w-56,t,20);label(b,12,39,w-56,d,16,muted);};
 if(page_==Page::Routines){
   heading("Dot routines","Useful things your Dot has shared");
   auto* list=box(content_,16,76,w-32,224,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);
   const char* names[]={"Catch-up","Watchtower","Next from Dot","Briefing Library","Delivery Receipts","Quick Re-ask"};
   const char* subs[]={"Observed changes only","Shared project observations","Actual timed reminders","Last received briefings","Receipt feed not synced","Text requests not enabled"};
   for(unsigned i=0;i<6;++i){auto* row=button(list,0,int(i)*65,w-38,57,"",1001+i,this,clicked);
    data_label(row,10,4,w-65,names[i],compact_title_font_px(),text);data_label(row,10,31,w-65,subs[i],compact_body_font_px(),muted);}
   back(1007);return;
 }
 if(page_==Page::CatchupDetail){
   heading("Catch-up","Changes since your local baseline");
   if(!live||!daily_history_.available())blurb(78,"Not synced","No protected snapshots observed yet.");
   else {
     const char* labels[]={"Active work","Completed list","Reminders","Action items","Briefing"};
     label(content_,18,72,w-36,std::to_string(daily_history_.changes())+" listed sections changed",18,teal);
     auto* list=box(content_,16,100,w-32,157,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);
     int y=0;
     for(size_t i=0;i<5;++i){
       auto* row=box(list,0,y,w-38,29,surface,7);
       label(row,7,3,w-148,labels[i],14,text);
       label(row,w-148,3,103,daily_history_.changed(i)?"Changed":daily_history_.comparable(i)?"Same listed":"Not synced",14,daily_history_.changed(i)?orange:muted,true);
       y+=33;
       const auto present=[&](std::string_view title,uint64_t hash){
         if(!daily_history_.newly_listed(i,hash))return;
         data_label(list,8,y,w-55,std::string(title),14,teal);y+=23;
       };
       if(i==0)for(const auto& e:work_items_)present(e.title,dotdock::daily_hash({e.title,e.detail,e.blocked?"1":"0"}));
       if(i==1)for(const auto& e:completed_items_)present(e.title,dotdock::daily_hash({e.title,e.detail}));
       if(i==2)for(const auto& e:reminders_)present(e.title,dotdock::daily_hash({e.title,e.when,std::to_string(e.urgency)}));
       if(i==3)for(const auto& e:actions_)present(e.title,dotdock::daily_hash({e.title,e.detail,e.due?"1":"0"}));
       if(i==4)for(const auto& e:daily_reports_)present(e.title,dotdock::daily_hash({e.title,e.summary,e.detail}));
       // A removal can mean a truncated rolling feed changed. Never claim
       // that it completed, was deleted, or is absent from the account.
       if(daily_history_.removed_or_replaced(i)){data_label(list,8,y,w-55,"Listed entries also changed",14,muted);y+=23;}
     }
     auto* b=button(content_,16,263,w-32,38,"Mark seen on dock",1009,this,clicked,teal);
     if(!daily_history_.changes())lv_obj_add_state(b,LV_STATE_DISABLED);
   }
   back();return;
 }
 if(page_==Page::Watchtower){
   heading("Watchtower","Structured monitor checks not synced");
   if(!live||!work_visible()||work_demo_)blurb(78,"Not synced","No shared project observations.");
   else if(work_items_.empty())blurb(78,"No listed observations","This is not a monitor all-clear.");
   else{
     auto* list=box(content_,16,77,w-32,221,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);
     label(list,2,0,w-42,"Shared project observations",14,muted);
     int y=24;for(const auto& e:work_items_){
        auto* row=box(list,0,y,w-38,115,surface,12);
        data_label(row,10,8,w-58,e.title,18,text);
        auto* detail=label(row,10,35,w-58,e.detail,14,muted);
        lv_obj_set_height(detail,73);lv_label_set_long_mode(detail,LV_LABEL_LONG_DOT);
        y+=123;
     }
   }
   back();return;
 }
 if(page_==Page::NextDot){
   heading("Next from Dot","Only listed, explicit timed reminders");
   const Reminder* upcoming=nullptr;int64_t best=0;bool valid=true;
   const auto clock=app_now()/1000ULL;
   if(live&&reminders_visible()&&!attention_demo_){
      for(const auto& x:reminders_){int64_t t=0;if(!dotdock::scheduled_utc(x.when,t)){valid=false;continue;}
        if(clock&&t<int64_t(clock))continue;
        if(!upcoming||t<best){upcoming=&x;best=t;}
      }
   }
   if(!live||!reminders_visible()||attention_demo_)blurb(81,"Not synced","No timed reminder feed available.");
   else if(!valid)blurb(81,"Schedule needs review","A listed time could not be compared safely.");
   else if(!upcoming)blurb(81,"No listed future times","This does not include other scheduled jobs.");
   else{
     auto* card=box(content_,16,81,w-32,153,surface,16);
     label(card,12,9,w-56,clock?"Next listed reminder":"Earliest listed time",16,teal);
     data_label(card,12,40,w-56,upcoming->title,compact_title_font_px(),text,2);
     label(card,12,96,w-56,upcoming->when,16,muted);
     if(clock){const auto minutes=(uint64_t(best)-clock+59)/60;const auto span=minutes>=1440?std::to_string(minutes/1440)+"d "+std::to_string(minutes%1440/60)+"h":minutes>=60?std::to_string(minutes/60)+"h "+std::to_string(minutes%60)+"m":std::to_string(minutes)+" min";
        label(card,12,121,w-56,"In "+span,16,teal);}
     else label(card,12,121,w-56,"Device clock unavailable",14,muted);
   }
   button(content_,16,249,w-32,46,"All listed reminders",1015,this,clicked);
   back();return;
 }
 if(page_==Page::BriefingLibrary){
   heading("Briefing Library","Last two received here / this session");
   if(!live||!reports_visible()||reports_demo_||!daily_history_.size())blurb(78,"No archived briefing","Only scheduled reports received while linked appear here.");
   else for(size_t i=0;i<daily_history_.size();++i){const auto* b=daily_history_.brief(i);
      auto* card=button(content_,16,80+int(i)*78,w-32,70,"",1011+unsigned(i),this,clicked);
      data_label(card,10,5,w-52,b->title,compact_title_font_px(),b->read?text:teal);
      data_label(card,10,38,w-52,b->summary,compact_body_font_px(),muted);}
   button(content_,16,250,w-32,46,"Clear local history",1010,this,clicked);back();return;
 }
 if(page_==Page::BriefingRead){
   const dotdock::ArchivedBrief* b=nullptr;
   if(live&&reports_visible()&&!reports_demo_)for(size_t i=0;i<daily_history_.size();++i){const auto* x=daily_history_.brief(i);if(x&&dotdock::daily_hash({x->title,x->summary})==archive_selected_&&x->observed_ms==archive_observed_){b=x;break;}}
   heading("Read briefing","Actual report / swipe to read");
   if(!b)blurb(78,"Report unavailable","Local history expired or is not synced.");
   else{
     auto* body=box(content_,16,76,w-32,221,surface,14);lv_obj_add_flag(body,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(body,LV_DIR_VER);
     auto* summary=label(body,10,10,w-58,b->summary,reading_font_px(),teal);
     lv_label_set_long_mode(summary,LV_LABEL_LONG_WRAP);lv_obj_set_height(summary,LV_SIZE_CONTENT);lv_obj_update_layout(summary);
     auto* detail=label(body,10,22+lv_obj_get_height(summary),w-58,b->detail,reading_font_px(),text);
     lv_label_set_long_mode(detail,LV_LABEL_LONG_WRAP);lv_obj_set_height(detail,LV_SIZE_CONTENT);
   }
   back(1013);return;
 }
 if(page_==Page::DeliveryReceipts){
   heading("Delivery Receipts","Outbound action evidence only");
   blurb(78,"Receipts not synced","No receipt feed is enabled. No delivery or read status is inferred.");
   back();return;
 }
 heading("Quick Re-ask","Fresh requests, not saved answers");
 blurb(78,"Text requests not enabled","Use the existing talk button. Saved views are snapshots, not fresh replies.");
 button(content_,16,244,w-32,46,"Go to talk",1014,this,clicked,teal);back();
}
void DotDockHome::render_attention(int w,bool reminders){
 const bool att=reminders?reminders_visible():actions_visible();label(content_,16,9,w-32,reminders?"Reminders":"Action items",24);label(content_,16,44,w-32,att?(attention_demo_?"Example items / demo":"Synced items"):"Feed not connected",16,muted);
 const auto count=reminders?reminders_.size():actions_.size();
 if(!att||!count){auto* card=box(content_,16,85,w-32,100,surface);label(card,14,12,w-60,att?"All clear":"Not synced",20);label(card,14,48,w-60,att?"Nothing on the list.":"Link your Dot to see your items.",16,muted);return;}
 auto* list=box(content_,16,78,w-32,228,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);
 int y=0;auto item=[&](const std::string& title,const std::string& sub,bool due,unsigned id){
     auto* card=button(list,0,y,w-32,70,"",id,this,clicked,due?0x3A3028:surface);
     box(card,12,13,8,8,due?orange:teal,4);
     data_label(card,28,6,w-67,title,compact_title_font_px(),text);
     data_label(card,28,38,w-94,sub,compact_body_font_px(),due?orange:muted);
     label(card,w-58,36,22,">",20,due?orange:teal,true);y+=78;
 };
 if(reminders){for(unsigned i=0;i<reminders_.size();++i){const auto& r=reminders_[i];item(r.title,r.when,r.urgency==2,740+i);}}
 else {for(unsigned i=0;i<actions_.size();++i){const auto& a=actions_[i];item(a.title,a.detail,a.due,720+i);}}
 button(content_,16,316,w-32,38,"Back to Inbox",102,this,clicked);
}
dotdock::QuietSignal DotDockHome::quiet_signal() const {
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if(!status_linked_&&!ptt_live_)return {needs_count(),unsigned(work_visible())+unsigned(reminders_visible())+unsigned(actions_visible())};
#endif
    if(!durable_device_link_||!status_linked_||!wifi_ready_||!status_until_||os::now_ms()>=status_until_)return {};
    return {needs_count(),unsigned(work_visible())+unsigned(reminders_visible())+unsigned(actions_visible())};
}
std::string DotDockHome::quiet_caption(bool idle) const {
    const auto q=quiet_signal();
    if(!q.available())return "Attention not synced";
    if(!q.count)return q.complete()?"No listed urgent items":"Partial feed / no listed items";
    return std::to_string(q.count)+(q.count==1?" listed item":" listed items")+(q.complete()?(idle?"":" to review"):" / partial feed");
}
namespace {
std::string duration_label(uint32_t seconds){
    const auto minutes=(seconds+59)/60;
    if(minutes>=1440)return std::to_string(minutes/1440)+"d "+std::to_string((minutes%1440)/60)+"h";
    if(minutes>=60)return std::to_string(minutes/60)+"h "+std::to_string(minutes%60)+"m";
    return std::to_string(minutes)+"m";
}
}
void DotDockHome::render_allowance(int w){
    label(content_,16,8,w-32,"Allowance runway",24,text);
    label(content_,16,46,w-32,"Work/Codex weekly · not Dot quota",16,muted);
    const auto ms=os::now_ms();
    const bool measured=durable_device_link_&&status_linked_&&status_until_&&ms<status_until_&&usage_.label()=="Work/Codex weekly"&&usage_.reset_after_seconds()<=dotdock::AllowanceRunway::window_s&&usage_.remaining_reset_seconds(ms)>0;
    const bool live=measured&&wifi_ready_&&usage_.state(ms)==dotdock::UsageGlance::State::Fresh;
    auto* c=box(content_,16,78,w-32,84,surface,16);
    if(measured){
        label(c,14,6,w-60,std::to_string(usage_.percent())+"% remaining",32,live?(usage_.percent()<=15?orange:teal):muted);
        const auto reset=duration_label(usage_.remaining_reset_seconds(ms));
        label(c,14,54,w-60,live?"Resets in "+reset:"Measured "+std::to_string(usage_.observed_age_seconds(ms)/60)+"m ago · reset "+reset,16,muted);
        box(c,14,44,w-60,5,line,3);
        if(usage_.percent()>0)box(c,14,44,std::max(1,(w-60)*usage_.percent()/100),5,live?(usage_.percent()<=15?orange:teal):muted,3);
    }else{
        label(c,14,10,w-60,"Usage not current",24,muted);
        label(c,14,49,w-60,"Waiting for a fresh weekly reading",16,muted);
    }
    auto* history=box(content_,16,170,w-32,104,surface,16);
    label(history,12,6,w-56,"Ordered readings · last 24h",16,muted);
    const bool history_current=measured&&runway_.matches_window(usage_.label(),usage_.reset_after_seconds(),ms,static_cast<uint32_t>(usage_.observed_age_seconds(ms)));
    if(history_current&&runway_.size()>=2){
        const int plot=w-58,height=46,y=79,step=std::max(1,plot/int(runway_.size()));
        box(history,12,y,plot,1,line,0);
        for(size_t i=0;i<runway_.size();++i){const auto p=runway_.point(i);if(!p.percent)continue;const int bar=std::max(1,height*p.percent/100);box(history,12+int(i)*step,y-bar,std::max(1,step-2),bar,live?teal:muted,1);}
        label(history,12,83,w-56,std::to_string(runway_.size())+" readings since boot",16,muted);
    }else label(history,12,43,w-56,measured?"Collecting actual readings":"No current history shown",16,muted);
    const auto estimate=live&&history_current?runway_.projection(usage_.percent(),ms):dotdock::AllowanceRunway::Projection{};
    using E=dotdock::AllowanceRunway::Estimate;
    std::string forecast=live?"More readings needed for estimate":measured?"Forecast needs a fresh reading":"Forecast unavailable";
    if(estimate.state==E::NoMeasuredChange)forecast="No measured decrease yet";
    else if(estimate.state==E::Exhausted)forecast="No remaining allowance";
    else if(estimate.state==E::BeforeReset)forecast="At this pace: ~"+duration_label(estimate.seconds)+" left";
    else if(estimate.state==E::ThroughReset)forecast="Recent pace: likely through reset";
    label(content_,17,282,w-34,forecast,16,estimate.state==E::BeforeReset?orange:muted,true);
    button(content_,16,315,w-32,40,"Back to Home",100,this,clicked);
}
void DotDockHome::idle_clicked(lv_event_t* event){
    auto* self=static_cast<DotDockHome*>(lv_event_get_user_data(event));
    if(!self)return;
    self->idle_dismissed_=os::now_ms();
    // Keep the cover as the sole pointer target for the entire click; hide
    // after LVGL reports CLICKED, never on the initial press or activity tick.
    self->close_idle_cards();
}
void DotDockHome::close_idle_cards(){
    if(idle_overlay_)lv_obj_delete(idle_overlay_);
    idle_overlay_=idle_title_=idle_value_=idle_detail_=idle_indicator_=nullptr;
    idle_meter_=idle_meter_fill_=idle_source_=idle_chart_=idle_legend_opened_=idle_legend_closed_=nullptr;
    idle_bars_={};idle_days_={};idle_unknown_={};
    idle_started_=idle_current_since_=0;idle_key_.clear(); // Keep only the last slot ID for fair rotation next time.
}
void DotDockHome::set_idle_standby(bool suspended){
    if(idle_suspended_==suspended)return;
    idle_suspended_=suspended;idle_dismissed_=os::now_ms();
    if(suspended)close_idle_cards();
}
unsigned DotDockHome::idle_feed_categories() const {
    return display_preferences_.idle_cards&&durable_device_link_&&unlink_ui_==UnlinkUi::None
           ? unsigned(display_preferences_.idle_categories)&(dotdock::IdleTrend|dotdock::IdlePublic):0;
}
void DotDockHome::clear_idle_snapshot(){idle_feed_.clear();idle_key_.clear();if(root_)refresh_idle_cards(os::now_ms());}
bool DotDockHome::apply_idle_snapshot(std::string_view raw,uint64_t issued,uint64_t expires,uint64_t trusted){
    const auto mask=idle_feed_categories();
    if(!mask||!wifi_ready_||!trusted){clear_idle_snapshot();return false;}
    const bool ok=idle_feed_.accept(raw,issued,expires,trusted,os::now_ms(),mask);
    idle_key_.clear();if(root_)refresh_idle_cards(os::now_ms());return ok;
}
void DotDockHome::paint_idle_card(const dotdock::IdleCard& c,unsigned index,unsigned count,uint64_t wall){
    using K=dotdock::IdleKind;
    std::string key=c.id+":"+c.title+":"+c.value+":"+c.detail+":"+c.source+":"+std::to_string(c.meter)+":"+std::to_string(index)+":"+std::to_string(count)+":"+std::to_string(display_preferences_.text_size);
    if(c.kind==K::Trend)for(const auto& d:c.days)key+=d.date+":"+std::to_string(d.opened)+":"+std::to_string(d.closed)+":";
    if(c.kind==K::Headline&&wall>=c.published)key+=":"+std::to_string((wall-c.published)/60000);
    if(c.observed&&wall>=c.observed)key+=":"+std::to_string((wall-c.observed)/60000);
    if(key==idle_key_)return;
    idle_key_=std::move(key);
    lv_label_set_text(idle_title_,c.title.c_str());lv_label_set_text(idle_value_,c.value.c_str());lv_label_set_text(idle_detail_,c.detail.c_str());
    lv_obj_set_style_text_color(idle_value_,aurora::rgb(c.alert?orange:teal),0);
    lv_obj_add_flag(idle_chart_,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(idle_meter_,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(idle_source_,LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(idle_value_,12,88);lv_obj_set_height(idle_value_,58);lv_obj_set_style_text_font(idle_value_,aurora::font(48),0);lv_label_set_long_mode(idle_value_,LV_LABEL_LONG_DOT);
    lv_obj_set_pos(idle_detail_,14,158);lv_obj_set_height(idle_detail_,58);lv_obj_set_style_text_font(idle_detail_,aurora::font(16),0);lv_label_set_long_mode(idle_detail_,LV_LABEL_LONG_DOT);
    if(c.kind==K::Headline||c.kind==K::Idea){
        lv_obj_set_pos(idle_value_,12,80);lv_obj_set_height(idle_value_,98);lv_obj_set_style_text_font(idle_value_,display_preferences_.text_size?&aurora::jost24:&aurora::jost22,0);
        lv_obj_set_style_text_color(idle_value_,aurora::rgb(text),0);
        lv_obj_set_pos(idle_detail_,14,180);lv_obj_set_height(idle_detail_,58);lv_obj_set_style_text_font(idle_detail_,display_preferences_.text_size?&aurora::jost18:&aurora::jost16,0);
        std::string source=c.source;if(c.kind==K::Headline&&wall>=c.published)source+=" · "+duration_label(uint32_t((wall-c.published)/1000))+" ago";
        lv_label_set_text(idle_source_,source.c_str());lv_obj_remove_flag(idle_source_,LV_OBJ_FLAG_HIDDEN);
    }else if(c.kind==K::Trend){
        const auto& today=c.days.back();unsigned known=0;int maxv=1;
        for(const auto& d:c.days)if(d.closed>=0){++known;maxv=std::max({maxv,d.opened,d.closed});}
        lv_obj_set_style_text_font(idle_value_,aurora::font(today.opened>999||today.closed>999?20:24),0);lv_obj_set_pos(idle_value_,12,80);lv_obj_set_height(idle_value_,34);
        const auto value=today.closed<0?std::string("Today incomplete"):c.recorded?std::to_string(today.closed)+" recorded today":std::to_string(today.opened)+" opened · "+std::to_string(today.closed)+" closed";
        lv_label_set_text(idle_value_,value.c_str());
        lv_obj_set_pos(idle_detail_,14,114);lv_obj_set_height(idle_detail_,42);
        lv_label_set_text(idle_detail_,c.recorded?"Selected work · retained milestones":today.closed>=0?"Action items · today so far":"Action items · today unknown");
        if(known>=2){
            lv_obj_remove_flag(idle_chart_,LV_OBJ_FLAG_HIDDEN);
            if(c.recorded){lv_obj_add_flag(idle_legend_opened_,LV_OBJ_FLAG_HIDDEN);lv_label_set_text(idle_legend_closed_,"Recorded only");}
            else {lv_obj_remove_flag(idle_legend_opened_,LV_OBJ_FLAG_HIDDEN);lv_label_set_text(idle_legend_closed_,"Closed");}
            for(size_t i=0;i<7;++i){const auto& d=c.days[i];
                const bool valid=d.closed>=0;const int vals[]={d.opened,d.closed};
                for(unsigned j=0;j<2;++j){auto* bar=idle_bars_[i*2+j];if(!valid||vals[j]<=0){lv_obj_add_flag(bar,LV_OBJ_FLAG_HIDDEN);continue;}
                    const int height=std::max(1,46*vals[j]/maxv);lv_obj_set_height(bar,height);lv_obj_set_y(bar,67-height);lv_obj_remove_flag(bar,LV_OBJ_FLAG_HIDDEN);}
                lv_label_set_text(idle_days_[i],d.date.substr(8,2).c_str());lv_label_set_text(idle_unknown_[i],valid?(d.opened<=0&&d.closed==0?"0":""):"—");
            }
        }
        std::string source=known>=2?"7 days · ":"Limited readings · ";source+=c.source;
        if(wall>=c.observed)source+=" · "+duration_label(uint32_t((wall-c.observed)/1000))+" ago";
        lv_label_set_text(idle_source_,source.c_str());lv_obj_remove_flag(idle_source_,LV_OBJ_FLAG_HIDDEN);
    }else if(c.kind==K::Metric&&c.observed&&wall>=c.observed){
        const auto source="As of "+duration_label(uint32_t((wall-c.observed)/1000))+" ago";lv_label_set_text(idle_source_,source.c_str());lv_obj_remove_flag(idle_source_,LV_OBJ_FLAG_HIDDEN);
    }else if(c.meter>=0){
        lv_obj_remove_flag(idle_meter_,LV_OBJ_FLAG_HIDDEN);
        if(c.meter>0){lv_obj_remove_flag(idle_meter_fill_,LV_OBJ_FLAG_HIDDEN);lv_obj_set_width(idle_meter_fill_,(width_-84)*c.meter/100);}
        else lv_obj_add_flag(idle_meter_fill_,LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(idle_indicator_,(std::to_string(index+1)+" / "+std::to_string(count)+"  •  Rotating display").c_str());
}
void DotDockHome::refresh_idle_cards(uint64_t now){
    using namespace dotdock;
    const auto wall=app_now();const auto remote_wall=idle_feed_.trusted_wall(now);const auto mask=unsigned(display_preferences_.idle_categories);
    idle_feed_.prune(remote_wall,now,idle_feed_categories());
    const bool busy=native_talk_.recording()||durable_voice_ui_==DurableVoiceUi::Connecting||
        durable_voice_ui_==DurableVoiceUi::WaitingPhone||durable_voice_ui_==DurableVoiceUi::WaitingNative||durable_voice_ui_==DurableVoiceUi::Cancelling||
        (ptt_!=Ptt::Off&&ptt_!=Ptt::Idle)||software_update_.busy||software_update_.restarting;
    if(idle_suspended_||!display_preferences_.idle_cards||unlink_ui_!=UnlinkUi::None||!root_){close_idle_cards();return;}
    // Preserve the sole opaque cover even when any background update rebuilds Home.
    if(!idle_overlay_&&(page_!=Page::Home||busy||lv_obj_get_screen(root_)!=lv_display_get_screen_active(lv_obj_get_display(root_))))return;
    const auto delay=idle_card_delay_ms(display_preferences_.idle_delay_s);
    const auto inactive=lv_display_get_inactive_time(lv_obj_get_display(root_));
    const auto remaining=idle_remaining_ms(display_preferences_.timeout_s,inactive);
    if(!idle_overlay_){
        if(!idle_can_start(display_preferences_.idle_delay_s,display_preferences_.timeout_s,inactive)||(idle_dismissed_&&now-idle_dismissed_<delay))return;
        const int h=lv_obj_get_height(root_);
        idle_overlay_=box(root_,0,0,width_,h,bg,0);lv_obj_add_flag(idle_overlay_,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_flag(idle_overlay_,LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_remove_flag(idle_overlay_,LV_OBJ_FLAG_EVENT_BUBBLE);lv_obj_add_event_cb(idle_overlay_,idle_clicked,LV_EVENT_CLICKED,this);
        label(idle_overlay_,16,28,width_-32,"DOTDOCK  /  GLANCE",16,muted,true);
        auto* panel=box(idle_overlay_,16,h/5,width_-32,h*3/5,surface,28);
        box(panel,(width_-32)/2-25,18,50,4,teal,2);
        idle_title_=label(panel,12,42,width_-56,"",20,muted,true);
        idle_value_=label(panel,12,88,width_-56,"",48,teal,true);
        idle_detail_=label(panel,14,158,width_-60,"",16,muted,true);
        idle_meter_=box(panel,26,h*3/5-42,width_-84,7,line,3);idle_meter_fill_=box(idle_meter_,0,0,1,7,teal,3);
        idle_source_=label(panel,12,h*3/5-31,width_-56,"",14,muted,true);lv_obj_set_height(idle_source_,19);lv_label_set_long_mode(idle_source_,LV_LABEL_LONG_DOT);
        idle_chart_=box(panel,14,151,width_-60,101,surface,0);
        const int step=(width_-60)/7;
        box(idle_chart_,0,67,width_-60,1,line,0);
        for(unsigned i=0;i<7;++i){const int x=int(i)*step;
            idle_bars_[i*2]=box(idle_chart_,x+4,66,10,1,teal,1);idle_bars_[i*2+1]=box(idle_chart_,x+16,66,10,1,orange,1);
            idle_days_[i]=label(idle_chart_,x,72,step,"",14,muted,true);idle_unknown_[i]=label(idle_chart_,x,45,step,"",14,muted,true);
        }
        idle_legend_opened_=label(idle_chart_,1,0,126,"Opened",14,teal);idle_legend_closed_=label(idle_chart_,130,0,120,"Closed",14,orange);
        idle_indicator_=label(idle_overlay_,14,h-73,width_-28,"",16,muted,true);
        label(idle_overlay_,16,h-39,width_-32,"Tap anywhere to return",16,teal,true);
        idle_started_=now;idle_current_since_=0;idle_key_.clear();
    }
    // Compact stable ID choices; at most six feed cards + six local cards. No per-frame heap models or I/O.
    enum Code{Clock,Attention,Allowance,Work,Countdown,Catchup,Remote};
    struct Choice{Code code;const IdleCard* data;std::string_view id;};
    std::array<Choice,12> choices{};unsigned n=0;
    auto add=[&](Code c,std::string_view id,const IdleCard* p=nullptr){if(n<choices.size())choices[n++]={c,p,id};};
    const auto q=quiet_signal();const bool alert=(mask&IdleAttention)&&q.available()&&q.count;
    const bool fresh=durable_device_link_&&status_linked_&&wifi_ready_&&status_until_&&now<status_until_;
    const bool use= fresh&&usage_.label()=="Work/Codex weekly"&&usage_.reset_after_seconds()<=AllowanceRunway::window_s&&usage_.state(now)==UsageGlance::State::Fresh;
    uint64_t target=0;bool comparable=true;
    if((mask&IdleCountdown)&&fresh&&wall&&reminders_visible()&&!attention_demo_)for(const auto& r:reminders_){int64_t t=0;if(!scheduled_utc(r.when,t)){comparable=false;break;}const auto ms=uint64_t(t)*1000;if(ms>wall&&(!target||ms<target))target=ms;}
    const bool catchup=(mask&IdleCatchup)&&fresh&&routine_status_visible()&&daily_history_.changes();
    const bool extras=idle_feed_.size()||(comparable&&target)||catchup;
    if(!extras)add(Clock,"clock");
    if((mask&IdleAttention)&&q.available())add(Attention,"attention");
    // Longer-text cards require enough reading time. Shortest screen timeout uses local/metric cards only.
    for(size_t i=0;i<idle_feed_.size();++i){const auto* c=idle_feed_.get(i);if(!c)continue;
        const bool readable=remaining>=idle_card_period_ms||(idle_current_since_&&idle_current_id_==c->id);
        if(c->kind==IdleKind::Trend){unsigned known=0;for(const auto& d:c->days)known+=d.closed>=0;if(known&&readable)add(Remote,c->id,c);}
        else if(c->kind==IdleKind::Metric||readable)add(Remote,c->id,c);
    }
    if(comparable&&target)add(Countdown,"countdown");
    if(catchup)add(Catchup,"catchup");
    if((mask&IdleAllowance)&&use)add(Allowance,"allowance");
    if((mask&IdleWork)&&fresh&&work_visible()&&!work_demo_)add(Work,"work");
    if(extras||!n)add(Clock,"clock");
    const auto period=idle_card_period_ms;
    unsigned index=0;bool found=false;for(unsigned i=0;i<n;++i)if(choices[i].id==idle_current_id_){index=i;found=true;break;}
    // With more cards than a finite awake period can show, resume after
    // the last displayed slot on the next idle session. Preserve the old
    // clock-first cycle for the small built-in-only display.
    if(!idle_current_since_)index=extras&&found?(index+1)%n:0;
    if(choices[index].id!=idle_current_id_||!idle_current_since_||now<idle_current_since_){idle_current_since_=now;idle_current_id_=choices[index].id;}
    else if(n>1&&remaining>=idle_card_min_ms&&now-idle_current_since_>=period){const auto steps=(now-idle_current_since_)/period;index=unsigned((index+steps)%n);idle_current_since_+=steps*period;idle_current_id_=choices[index].id;}
    const auto& selected=choices[index];if(selected.data){paint_idle_card(*selected.data,index,n,remote_wall);return;}
    IdleCard c;c.id=selected.id;c.kind=IdleKind::Metric;
    switch(selected.code){
    case Clock:c.kind=IdleKind::Clock;c.title="YOUR DESK";c.detail=wifi_ready_?(durable_device_link_?"Dot linked":"Wi-Fi connected"):"Offline";
        if(host_clock_&&clock_)c.value=lv_label_get_text(clock_);else if(wall>=1600000000000ULL){char t[16];const auto mins=wall/60000%1440;std::snprintf(t,sizeof(t),"%02llu:%02llu",static_cast<unsigned long long>(mins/60),static_cast<unsigned long long>(mins%60));c.value=t;c.detail="UTC · "+c.detail;}else c.value="Ready";break;
    case Attention:c.kind=IdleKind::Urgent;c.title="NEEDS YOU";c.value=std::to_string(q.count);c.detail=q.complete()?"Listed urgent items":"Listed items · partial feed";c.alert=alert;break;
    case Allowance:c.title="WORK/CODEX WEEKLY";c.value=std::to_string(usage_.percent())+"%";c.detail="Remaining · resets in "+usage_.reset_label(now);c.meter=int(usage_.percent());break;
    case Work:c.title="ACTIVE WORK";c.value=std::to_string(work_count(false));c.detail="Listed active work · "+std::to_string(work_count(true))+" listed blocker(s)";break;
    case Countdown:c.kind=IdleKind::Countdown;c.title="NEXT FROM DOT";c.value=duration_label(uint32_t(std::min<uint64_t>((target-wall+999)/1000,UINT32_MAX)));c.detail="Next listed reminder · time only";break;
    case Catchup:c.kind=IdleKind::Catchup;c.title="CATCH-UP";c.value=std::to_string(daily_history_.changes());c.detail="Listed sections changed since Mark seen";break;
    default:return;
    }
    paint_idle_card(c,index,n,wall);
}
void DotDockHome::render_needs_you(int w){
 const auto signal=quiet_signal();
 label(content_,16,9,w-32,"Needs you",24);
 label(content_,16,44,w-32,quiet_caption(false),16,muted);
 if(!signal.available()||!signal.count){auto* card=box(content_,16,85,w-32,124,surface);
    label(card,14,12,w-60,signal.available()?"No listed urgent items":"Not synced",20);
    label(card,14,49,w-60,signal.available()?(signal.complete()?"No urgent items in the shared feed.":"One or more categories not synced."):"Waiting for the current approved feed.",16,muted);
    button(content_,16,318,w-32,36,"All reminders & actions",102,this,clicked);return;}
 auto* list=box(content_,16,78,w-32,230,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);int y=0;
 auto item=[&](const std::string& title,const std::string& kind,const std::string& detail,unsigned id){
    auto* card=button(list,0,y,w-32,92,"",id,this,clicked,0x3A3028);
    box(card,12,11,8,8,orange,4);
    data_label(card,28,5,w-67,title,compact_title_font_px(),text);
    data_label(card,28,35,w-94,kind,16,orange);
    data_label(card,28,59,w-94,detail,compact_body_font_px(),muted);
    label(card,w-58,34,22,">",20,orange,true);y+=100;
 };
 if(reminders_visible()){for(unsigned i=0;i<reminders_.size();++i){const auto& r=reminders_[i];if(r.urgency==2)item(r.title,"Reminder",r.when,740+i);}}
 if(work_visible()){for(unsigned i=0;i<work_items_.size();++i){const auto& e=work_items_[i];if(e.blocked)item(e.title,"Blocker",e.detail,700+i);}}
 if(actions_visible()){for(unsigned i=0;i<actions_.size();++i){const auto& a=actions_[i];if(a.due)item(a.title,"Action item",a.detail,720+i);}}
 button(content_,16,318,w-32,36,"All reminders & actions",102,this,clicked);
}


void DotDockHome::open_item(unsigned id) {
    // IDs identify only local read-only records. No external action or network request.
    std::string title;
    if(id>=700&&id<712&&work_visible()&&id-700<work_items_.size()&&
       (page_==Page::Work||(page_==Page::Blockers&&work_items_[id-700].blocked))) title=work_items_[id-700].title;
    else if(id>=720&&id<732&&actions_visible()&&id-720<actions_.size()&&
       (page_==Page::Actions||(page_==Page::Blockers&&actions_[id-720].due))) title=actions_[id-720].title;
    else if(id>=740&&id<752&&reminders_visible()&&id-740<reminders_.size()&&
       (page_==Page::Reminders||(page_==Page::Blockers&&reminders_[id-740].urgency==2))) title=reminders_[id-740].title;
    else if(id>=770&&id<778&&page_==Page::Completed&&completed_visible()&&id-770<completed_items_.size())title=completed_items_[id-770].title;
    if(title.empty())return;
    activity_return_y_=(activity_list_&&(page_==Page::Work||page_==Page::Completed))?lv_obj_get_scroll_y(activity_list_):0;
    detail_return_=page_;detail_id_=id;detail_title_=std::move(title);page_=Page::ItemDetail;shown_key_.clear();refresh();
}
void DotDockHome::render_item_detail(int w) {
    std::string kind,detail,title;
    if(detail_id_>=700&&detail_id_<712&&work_visible()&&detail_id_-700<work_items_.size()){
       const auto& e=work_items_[detail_id_-700];if(e.title==detail_title_){title=e.title;detail=e.detail;kind=e.blocked?"BLOCKER":"ACTIVE WORK";}
    }else if(detail_id_>=720&&detail_id_<732&&actions_visible()&&detail_id_-720<actions_.size()){
       const auto& e=actions_[detail_id_-720];if(e.title==detail_title_){title=e.title;detail=e.detail;kind=e.due?"ACTION ITEM / DUE":"ACTION ITEM";}
    }else if(detail_id_>=740&&detail_id_<752&&reminders_visible()&&detail_id_-740<reminders_.size()){
       const auto& e=reminders_[detail_id_-740];if(e.title==detail_title_){title=e.title;detail=e.when;kind=e.urgency==2?"REMINDER / DUE":"REMINDER";}
    }else if(detail_id_>=770&&detail_id_<778&&completed_visible()&&detail_id_-770<completed_items_.size()){
       const auto& e=completed_items_[detail_id_-770];if(e.title==detail_title_){title=e.title;detail=e.detail;kind="COMPLETED";}
    }
    label(content_,16,9,w-32,"Item details",24);
    bool overflow=false;
    if(title.empty()){
      auto* card=box(content_,16,57,w-32,110,surface);label(card,14,14,w-60,"Item no longer synced",20);
      label(card,14,48,w-60,"Go back to see the current list.",16,muted);
    }else{
      auto* card=box(content_,16,56,w-32,208,surface,16);item_body_=card;item_rendered_id_=detail_id_;item_rendered_title_=title;
      lv_obj_add_flag(card,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(card,LV_OBJ_FLAG_CLICKABLE);
      lv_obj_remove_flag(card,LV_OBJ_FLAG_SCROLL_MOMENTUM);lv_obj_remove_flag(card,LV_OBJ_FLAG_SCROLL_ELASTIC);lv_obj_set_scroll_dir(card,LV_DIR_VER);
      label(card,13,10,w-66,kind,16,(kind=="ACTIVE WORK"||kind=="COMPLETED")?teal:orange);
      auto* t=label(card,13,43,w-66,title,24,text);lv_label_set_long_mode(t,LV_LABEL_LONG_WRAP);lv_obj_set_height(t,LV_SIZE_CONTENT);lv_obj_update_layout(t);
      int th=lv_obj_get_height(t);auto* d=label(card,13,54+th,w-66,detail,reading_font_px(),muted);lv_label_set_long_mode(d,LV_LABEL_LONG_WRAP);lv_obj_set_height(d,LV_SIZE_CONTENT);lv_obj_update_layout(d);
      auto* end=box(card,13,lv_obj_get_y(d)+lv_obj_get_height(d),1,12,surface,0);lv_obj_set_style_bg_opa(end,LV_OPA_TRANSP,0);
      lv_obj_update_layout(card);overflow=lv_obj_get_scroll_bottom(card)>0;
      lv_obj_set_scrollbar_mode(card,overflow?LV_SCROLLBAR_MODE_ON:LV_SCROLLBAR_MODE_OFF);
      lv_obj_set_style_width(card,4,LV_PART_SCROLLBAR);lv_obj_set_style_bg_color(card,aurora::rgb(teal),LV_PART_SCROLLBAR);lv_obj_set_style_bg_opa(card,LV_OPA_COVER,LV_PART_SCROLLBAR);
      if(item_restore_y_>0)lv_obj_scroll_to_y(card,item_restore_y_,LV_ANIM_OFF);
      label(content_,18,275,w-36,overflow?"Swipe or tap More to read.":kind=="COMPLETED"?"Read-only completion history.":"Read-only. To respond, use your Dot in ChatGPT.",16,muted);
    }
    if(overflow){
      button(content_,16,320,90,36,"Back",760,this,clicked);
      button(content_,112,320,90,36,"Earlier",761,this,clicked);
      button(content_,208,320,w-224,36,"More",762,this,clicked);
    }else button(content_,16,320,w-32,36,"Back",760,this,clicked);
}
void DotDockHome::set_light_theme(bool on) {
    if(aurora::light==on)return;
    close_idle_cards();
    aurora::light=on;
    if(!root_)return;
    lv_obj_set_style_bg_color(root_,aurora::rgb(bg),0);
    lv_obj_set_style_bg_color(content_,aurora::rgb(bg),0);
    lv_obj_set_style_text_color(clock_,aurora::rgb(text),0);
    lv_obj_set_style_text_color(date_,aurora::rgb(muted),0);
    lv_obj_set_style_bg_color(usage_track_,aurora::rgb(line),0);
    lv_obj_set_style_bg_color(blocker_dot_,aurora::rgb(orange),0);
    if(ptt_badge_){
#ifdef DOTDOCK_SYNTHETIC_DEMO
        lv_obj_set_style_bg_color(lv_obj_get_parent(ptt_badge_),aurora::rgb(0x393028),0);lv_obj_set_style_text_color(ptt_badge_,aurora::rgb(teal),0);
#else
        lv_obj_set_style_bg_color(lv_obj_get_parent(ptt_badge_),aurora::rgb(surface),0);lv_obj_set_style_text_color(ptt_badge_,aurora::rgb(durable_device_link_?teal:muted),0);
#endif
    }
    shown_key_.clear();refresh();
}
bool DotDockHome::light_theme() const {return aurora::light;}
void DotDockHome::set_brief_hour(unsigned hour){
    if(hour>23||hour==brief_hour_)return;
    bool changed=(brief_hour_<12)!=(hour<12)||(brief_hour_>=17)!=(hour>=17);
    brief_hour_=hour;if(changed){shown_key_.clear();if(root_)refresh();}
}
void DotDockHome::set_clock_text(std::string time,std::string date){if(time.empty()||time.size()>9||date.empty()||date.size()>18)return;for(unsigned char c:time)if(c<32||c>126)return;for(unsigned char c:date)if(c<32||c>126)return;host_clock_=true;if(clock_)lv_label_set_text(clock_,time.c_str());if(date_)lv_label_set_text(date_,date.c_str());}
void DotDockHome::set_status_link(bool active){if(active&&unlink_ui_!=UnlinkUi::None)return;if(status_linked_==active)return;status_linked_=active;clear_status_snapshot();if(ptt_badge_)lv_label_set_text(ptt_badge_,ptt_live_?"Test":active?"Live":"Offline");shown_key_.clear();if(root_)refresh();}
void DotDockHome::clear_status_snapshot(){clear_daily_history();status_until_=0;detail_title_.clear();detail_id_=0;work_items_.clear();completed_items_.clear();completed_available_=false;daily_reports_.clear();reminders_.clear();actions_.clear();work_available_=reports_available_=reminders_available_=actions_available_=false;work_demo_=reports_demo_=attention_demo_=completed_demo_=false;usage_.clear();runway_.clear();shown_key_.clear();if(root_)refresh();}
bool DotDockHome::apply_status_snapshot(std::string_view data,unsigned ttl_ms,unsigned age_seconds){
 if(unlink_ui_!=UnlinkUi::None||!status_linked_||data.empty()||data.size()>7800||ttl_ms==0||ttl_ms>9000000||age_seconds>9000)return false;
 auto p=from_json(data,7);if(!p||p.value().type()!=Value::Type::Map)return false;const auto& doc=p.value();auto field=[&](const char*k){return doc.find(k);};auto ver=field("version");if(!ver||ver->type()!=Value::Type::Int||ver->as_int()!=1||(doc.as_map().size()!=6&&!(doc.as_map().size()==7&&field("completed"))))return false;
 const auto safe=[](const Value* v,size_t max){if(!v||v->type()!=Value::Type::String)return false;const auto& s=v->as_string();if(s.empty()||s.size()>max)return false;for(size_t i=0;i<s.size();){unsigned char c=s[i];if(c<32||c==127)return false;if(c<128){++i;continue;}size_t bad=0,n=json_detail::utf8_sequence(s,i,&bad);if(!n)return false;i+=n;}return true;};
 auto list=[&](const char*k){auto v=field(k);return v&&(v->is_null()||(v->type()==Value::Type::List&&v->as_list().size()<=12))?v:nullptr;};auto w=list("work"),r=list("reminders"),a=list("actions"),d=list("reports");auto u=field("usage");auto finished=field("completed");if((finished&&(!list("completed")||(!finished->is_null()&&finished->as_list().size()>8)))||!w||!r||!a||!d||!u||(!u->is_null()&&u->type()!=Value::Type::Map))return false;
 std::vector<WorkEntry> work;std::vector<CompletedEntry> completed;std::vector<Reminder> rem;std::vector<ActionItem> act;std::vector<DailyReport> reports;dotdock::UsageGlance live_usage;
 if(!w->is_null())for(const auto& x:w->as_list()){auto t=x.find("title"),detail=x.find("detail"),b=x.find("blocked");if(x.type()!=Value::Type::Map||x.as_map().size()!=3||!safe(t,64)||!safe(detail,140)||!b||b->type()!=Value::Type::Bool)return false;work.push_back({t->as_string(),detail->as_string(),b->as_bool()});}
 if(finished&&!finished->is_null())for(const auto& x:finished->as_list()){auto t=x.find("title"),detail=x.find("detail");if(x.type()!=Value::Type::Map||x.as_map().size()!=2||!safe(t,64)||!safe(detail,140))return false;completed.push_back({t->as_string(),detail->as_string()});}
 if(!r->is_null())for(const auto& x:r->as_list()){auto t=x.find("title"),when=x.find("when"),urg=x.find("urgency");if(x.type()!=Value::Type::Map||x.as_map().size()!=3||!safe(t,64)||!safe(when,80)||!urg||urg->type()!=Value::Type::Int||urg->as_int()<0||urg->as_int()>2)return false;rem.push_back({t->as_string(),when->as_string(),static_cast<unsigned>(urg->as_int())});}
 if(!a->is_null())for(const auto& x:a->as_list()){auto t=x.find("title"),detail=x.find("detail"),due=x.find("due");if(x.type()!=Value::Type::Map||x.as_map().size()!=3||!safe(t,64)||!safe(detail,140)||!due||due->type()!=Value::Type::Bool)return false;act.push_back({t->as_string(),detail->as_string(),due->as_bool()});}
 if(!d->is_null())for(const auto& x:d->as_list()){auto t=x.find("title"),summary=x.find("summary"),detail=x.find("detail");if(x.type()!=Value::Type::Map||x.as_map().size()!=3||!safe(t,64)||!safe(summary,140)||!safe(detail,1024))return false;reports.push_back({t->as_string(),summary->as_string(),detail->as_string()});}
 if(!u->is_null()){auto label=u->find("label"),pct=u->find("percent"),reset=u->find("reset_seconds");if(u->as_map().size()!=3||!safe(label,22)||!pct||pct->type()!=Value::Type::Int||pct->as_int()<0||pct->as_int()>100||!reset||reset->type()!=Value::Type::Int||reset->as_int()<1||reset->as_int()>31*86400)return false;if(!live_usage.set(label->as_string(),static_cast<int>(pct->as_int()),static_cast<uint32_t>(reset->as_int()),os::now_ms(),age_seconds))return false;}
 std::stable_sort(rem.begin(),rem.end(),[](const Reminder& l,const Reminder& r){return l.urgency>r.urgency;});std::stable_sort(act.begin(),act.end(),[](const ActionItem& l,const ActionItem& r){return l.due>r.due;});
 if(page_==Page::ReportDetail&&report_index_<daily_reports_.size()){
    const auto wanted=daily_reports_[report_index_].title;
    auto it=std::find_if(reports.begin(),reports.end(),[&](const DailyReport& e){return e.title==wanted;});
    if(it==reports.end()){page_=Page::Daily;report_body_=nullptr;}else report_index_=unsigned(it-reports.begin());
 }
 if(!u->is_null()&&durable_device_link_){
    runway_.observe(live_usage.label(),live_usage.percent(),static_cast<uint32_t>(u->find("reset_seconds")->as_int()),os::now_ms(),age_seconds);
 }
 // A newly arrived validated snapshot must not bridge a gap in the previous feed TTL.
 if(status_until_&&os::now_ms()>=status_until_)clear_daily_history(true);
 // Authenticated validated snapshot only. Null categories invalidate comparisons.
 const auto digest=[](bool supplied,const auto& entries,auto row){
    std::vector<uint64_t> hashes;hashes.reserve(entries.size());
    for(const auto& e:entries)hashes.push_back(row(e));
    return dotdock::daily_list(supplied,std::move(hashes));
 };
 daily_history_.observe({
    digest(!w->is_null(),work,[](const auto& e){return dotdock::daily_hash({e.title,e.detail,e.blocked?"1":"0"});}),
    digest(finished&&!finished->is_null(),completed,[](const auto& e){return dotdock::daily_hash({e.title,e.detail});}),
    digest(!r->is_null(),rem,[](const auto& e){return dotdock::daily_hash({e.title,e.when,std::to_string(e.urgency)});}),
    digest(!a->is_null(),act,[](const auto& e){return dotdock::daily_hash({e.title,e.detail,e.due?"1":"0"});}),
    digest(!d->is_null(),reports,[](const auto& e){return dotdock::daily_hash({e.title,e.summary,e.detail});})
 });
 routine_has_snapshot_=true;
 if(d->is_null()){daily_history_.clear_briefs();archive_selected_=archive_observed_=0;}
 else for(const auto& e:reports)daily_history_.observe_brief(e.title,e.summary,e.detail,os::now_ms());
 work_items_=std::move(work);completed_items_=std::move(completed);completed_available_=finished&&!finished->is_null();completed_demo_=false;reminders_=std::move(rem);actions_=std::move(act);daily_reports_=std::move(reports);usage_=std::move(live_usage);work_available_=!w->is_null();reminders_available_=!r->is_null();actions_available_=!a->is_null();reports_available_=!d->is_null();work_demo_=attention_demo_=reports_demo_=false;status_until_=os::now_ms()+ttl_ms;report_index_=std::min(report_index_,daily_reports_.empty()?0u:static_cast<unsigned>(daily_reports_.size()-1));shown_key_.clear();if(root_)refresh();return true;
}

void DotDockHome::render_display_preferences(int w){
    auto heading=[&](const std::string& title,const std::string& sub){
        label(content_,20,12,w-40,title,28);
        label(content_,20,51,w-40,sub,16,muted);
    };
    const bool busy=pending_display_until_!=0;
    const bool writable=bool(write_display_preference_)&&!busy;
    auto control=[&](int x,int y,int width,int height,const std::string& title,unsigned id,bool selected=false,bool enabled=true){
        auto* b=button(content_,x,y,width,height,title,id,this,clicked,selected?teal:surface);
        if(!enabled)lv_obj_add_state(b,LV_STATE_DISABLED);
        return b;
    };
    const std::string save_status=display_save_status_.empty()?(write_display_preference_?"Changes are saved locally.":"Settings storage unavailable."):display_save_status_;
    if(page_==Page::DisplaySettings){
        heading("Display controls",display_save_status_.empty()?"Brightness, timeout, text and idle":save_status);
        label(content_,20,73,w-40,"Brightness",16);
        control(16,96,62,44,"-",824,false,writable&&display_preferences_.brightness>10);
        control(w-78,96,62,44,"+",825,false,writable&&display_preferences_.brightness<255);
        label(content_,82,104,w-164,std::to_string((display_preferences_.brightness*100+127)/255)+"%",24,teal,true);
        control(16,148,w-32,44,"Screen timeout: "+timeout_text(display_preferences_.timeout_s),821);
        control(16,200,w-32,44,std::string("Reading text size: ")+kTextSizes[display_preferences_.text_size],822);
        control(16,252,(w-40)/2,44,display_preferences_.idle_cards?"Screensaver: On":"Screensaver: Off",826,false,writable);
        control(24+(w-40)/2,252,(w-40)/2,44,"Choose cards",827);
        control(16,304,w-32,44,"Screensaver delay: "+timeout_text(display_preferences_.idle_delay_s),828);
        return;
    }
    if(page_==Page::IdleDelay){
        heading("Screensaver delay","Start after inactivity on Home");
        const int cw=(w-40)/2;
        for(unsigned i=0;i<dotdock::idle_delays_s.size();++i){
            const int value=dotdock::idle_delays_s[i];
            control(16+int(i%2)*(cw+8),86+int(i/2)*52,cw,44,timeout_text(value),1030+i,value==display_preferences_.idle_delay_s,writable);
        }
        const int off=display_preferences_.timeout_s,delay=display_preferences_.idle_delay_s;
        const bool sleeps_first=off>0&&off<=delay+4;
        label(content_,20,245,w-40,sleeps_first?"Screen turns off first. Increase screen timeout to see cards.":"Screen timeout stays independent.",16,sleeps_first?orange:muted);
        label(content_,20,290,w-40,display_save_status_.empty()?"Current: "+timeout_text(delay):save_status,16,muted);
        control(16,313,w-32,44,"Back to display",823);return;
    }
    if(page_==Page::IdleCategories){
        heading("Screensaver cards","Local display options only");
        const char* categories[]={"Attention","Listed work","Allowance","Reminder time","Catch-up","7-day progress","News and ideas"};
        const int cw=(w-40)/2;
        for(unsigned i=0;i<7;++i){const bool on=display_preferences_.idle_categories&(1<<i);control(16+int(i%2)*(cw+8),85+int(i/2)*48,cw,44,std::string(categories[i])+(on?" · On":" · Off"),1020+i,on,writable);}
        label(content_,18,284,w-36,"New feeds require separate Dot approval.",14,muted);
        control(16,310,w-32,44,"Back to display",1027);return;
    }
    if(page_==Page::ScreenTimeout){
        heading("Screen timeout","Turn display off after inactivity");
        const int cw=(w-40)/2;
        for(unsigned i=0;i<kScreenTimeouts.size();++i){
            const int value=kScreenTimeouts[i];
            control(16+int(i%2)*(cw+8),86+int(i/2)*50,cw,44,timeout_text(value),830+i,
                value==display_preferences_.timeout_s,writable);
        }
        label(content_,20,292,w-40,display_save_status_.empty()?"Current: "+timeout_text(display_preferences_.timeout_s):save_status,16,muted);
        control(16,313,w-32,44,"Back to display",823);
        return;
    }
    heading("Reading text size","Cards, lists, and reading pages");
    for(unsigned i=0;i<kTextSizes.size();++i){
        control(16,86+int(i)*52,w-32,46,kTextSizes[i],850+i,
            int(i)==display_preferences_.text_size,writable);
    }
    auto* preview=label(content_,20,245,w-40,"Text preview",reading_font_px(),text,true);
    lv_label_set_long_mode(preview,LV_LABEL_LONG_WRAP);lv_obj_set_height(preview,LV_SIZE_CONTENT);
    label(content_,20,290,w-40,busy?save_status:display_save_status_,16,muted);
    control(16,313,w-32,44,"Back to display",823);
}
void DotDockHome::render_software_update(int w){
    const auto& st=software_update_;
    const bool installing=(st.busy&&!st.checking)||st.restarting;
    label(content_,20,12,w-40,"Software update",28);
    label(content_,20,51,w-40,build_version_.empty()?"Signed Wi-Fi updates":"Build "+build_version_,16,muted);
    auto* automatic=button(content_,16,80,w-32,44,st.auto_saving?"Saving auto-check...":st.auto_enabled?"Auto-check: On (6 hours)":"Auto-check: Off",865,this,clicked,st.auto_enabled?teal:surface);
    if(!st.configured||st.auto_saving||installing)lv_obj_add_state(automatic,LV_STATE_DISABLED);
    auto* status=label(content_,20,133,w-40,st.message.empty()?"Updates not configured":st.message,18,st.available?teal:text);
    lv_label_set_long_mode(status,LV_LABEL_LONG_WRAP);lv_obj_set_height(status,42);
    if(st.available||installing)label(content_,20,178,w-40,st.version,16,teal);
    if(installing){
        software_update_progress_=label(content_,20,205,w-40,std::to_string(std::min(100u,st.percent))+"%",24,teal,true);
        if(!st.restarting)button(content_,16,246,w-32,44,"Cancel update",863,this,clicked);
    }else if(st.checking){
        button(content_,16,203,w-32,44,"Cancel check",863,this,clicked);
        label(content_,20,258,w-40,"You can keep using DotDock.",16,muted);
    }else if(st.available){
        auto* install=button(content_,16,203,w-32,44,"Install signed update",862,this,clicked,teal);
        const int half=(w-40)/2;
        auto* check=button(content_,16,253,half,44,"Check again",861,this,clicked);
        if(!wifi_ready_){lv_obj_add_state(install,LV_STATE_DISABLED);lv_obj_add_state(check,LV_STATE_DISABLED);}
        button(content_,24+half,253,half,44,"Not now",863,this,clicked);
    }else{
        auto* check=button(content_,16,203,w-32,44,"Check GitHub now",861,this,clicked);
        if(!st.configured||!wifi_ready_)lv_obj_add_state(check,LV_STATE_DISABLED);
        label(content_,20,255,w-40,!st.configured?"Release feed not provisioned.":!wifi_ready_?"Connect to Wi-Fi first.":"Install only after your confirmation.",16,muted);
    }
    if(st.pref_error)label(content_,20,297,w-40,"Setting not saved; retry.",14,orange);
    else if(!software_update_action_note_.empty())label(content_,20,297,w-40,software_update_action_note_,14,orange);
    auto* back=button(content_,16,313,w-32,44,"Back to settings",864,this,clicked);
    if(installing)lv_obj_add_state(back,LV_STATE_DISABLED);
}
void DotDockHome::render_apps(int w,bool manage){
    label(content_,16,10,w-32,manage?"Manage apps":"Your apps",28);
    label(content_,16,45,w-32,manage?"Hide or remove local shortcuts":"Save useful public replies here.",16,muted);
    auto* list=box(content_,16,76,w-32,apps_note_.empty()?225:194,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(list,LV_DIR_VER);lv_obj_set_scrollbar_mode(list,LV_SCROLLBAR_MODE_AUTO);
    int y=2;const int lw=w-38;bool any=false;
    for(unsigned i=0;i<saved_apps_.size();++i)if(apps_linked_&&!saved_apps_[i].title.empty()){
        any=true;
        auto* row=button(list,0,y,lw,62,"",manage?886+i:890+i,this,clicked);
        data_label(row,12,7,lw-24,saved_apps_[i].title,20,text);
        auto stamp=dotdock::utc_string(saved_apps_[i].issued/1000);
        data_label(row,12,34,lw-24,manage?"Remove saved app":saved_apps_[i].spec.empty()?"Snapshot expired":"Saved "+stamp.substr(0,16)+"Z",16,muted);
        if(apps_busy_)lv_obj_add_state(row,LV_STATE_DISABLED);
        y+=70;
    }
    if(!manage){button(list,0,y,lw,46,"Dot routines",1000,this,clicked);y+=54;any=true;}
    const char* names[]={"Print cost","Focus timer",
#ifdef DOTDOCK_SYNTHETIC_DEMO
        "Material planner / Generated",
#else
        "Explore sample display",
#endif
        "Daily reports"};
    const unsigned ids[]={201,202,203,603};
    for(unsigned i=0;i<4;++i){
        const bool hidden=(apps_hidden_>>i)&1;
        if(!manage&&hidden)continue;
        any=true;
        auto* row=button(list,0,y,lw,46,manage?(std::string(hidden?"Show ":"Hide ")+names[i]):names[i],manage?882+i:ids[i],this,clicked);
        if(manage&&apps_busy_)lv_obj_add_state(row,LV_STATE_DISABLED);
        y+=54;
    }
    if(!any)label(list,8,16,lw-16,"No apps yet. Ask Dot for a public dashboard, then save it here.",20,muted);
    auto* control=button(content_,16,305,w-32,46,manage?"Back to Apps":"Manage apps",manage?881:880,this,clicked);
    if(apps_busy_)lv_obj_add_state(control,LV_STATE_DISABLED);
    if(!apps_note_.empty())label(content_,16,273,w-32,apps_note_,14,orange,true);
}
void DotDockHome::render() {
    timer_value_=timer_button_label_=nullptr;
    software_update_progress_=nullptr;
    halo_ = eye_left_ = eye_right_ = nullptr;avatar_eye_height_=halo_opa_=-1;
    const int generated_scroll=generated_body_&&page_==Page::Generated&&!generated_rendered_id_.empty()&&generated_.view_id()==generated_rendered_id_?lv_obj_get_scroll_y(generated_body_):0;
    generated_body_=nullptr;
    generated_.detach();
    report_restore_y_=0;
    if(report_body_&&page_==Page::ReportDetail&&reports_visible()&&report_index_<daily_reports_.size()
       &&daily_reports_[report_index_].title==report_rendered_title_)report_restore_y_=lv_obj_get_scroll_y(report_body_);
    report_body_=nullptr;
    activity_restore_y_=activity_return_pending_?activity_return_y_:0;activity_return_pending_=false;
    if(activity_list_&&activity_rendered_page_==page_&&((page_==Page::Work&&work_visible())||(page_==Page::Completed&&completed_visible())))activity_restore_y_=lv_obj_get_scroll_y(activity_list_);
    activity_list_=nullptr;
    settings_restore_y_=settings_list_&&page_==Page::Settings?lv_obj_get_scroll_y(settings_list_):0;
    settings_list_=nullptr;
    item_restore_y_=0;
    if(item_body_&&page_==Page::ItemDetail&&detail_id_==item_rendered_id_&&detail_title_==item_rendered_title_)item_restore_y_=lv_obj_get_scroll_y(item_body_);
    item_body_=nullptr;
    lv_obj_clean(content_);
    const int w = width_;
    const auto now = fixture_now();
    const auto s = session_.state();
    const bool visible = session_.visible(now) != nullptr;
    const bool routine=page_==Page::Routines||page_==Page::CatchupDetail||page_==Page::Watchtower||page_==Page::NextDot||page_==Page::BriefingLibrary||page_==Page::BriefingRead||page_==Page::DeliveryReceipts||page_==Page::QuickReask;
    const unsigned selected = routine?(routine_return_==Page::Apps?1u:2u):
        page_ == Page::Cost || page_ == Page::Timer || page_ == Page::Generated || page_==Page::ManageApps ? 1
        : page_ == Page::Details || page_==Page::Pairing || page_==Page::UnlinkConfirm || page_==Page::DisplaySettings || page_==Page::SoftwareUpdate || page_==Page::IdleCategories || page_==Page::IdleDelay ||
          page_==Page::ScreenTimeout || page_==Page::TextSize || page_==Page::SiteEntry || page_==Page::SiteReview || page_==Page::SiteHelp || page_==Page::SiteLinkReview                 ? 3
        : page_ == Page::Work || page_ == Page::Completed || page_ == Page::Daily || page_ == Page::ReportDetail || page_==Page::Allowance ? 0
        : page_ == Page::ItemDetail ? ((detail_return_==Page::Work||detail_return_==Page::Completed)?0:2)
        : page_ == Page::Blockers || page_ == Page::Reminders || page_ == Page::Actions || page_ == Page::MessageUpdates ? 2
                                                                                : unsigned(page_);
    const int theme=int(aurora::light);const bool all=nav_theme_!=theme||nav_selected_<0;
    for (unsigned i=0;i<4;++i) {
        if(!all&&(i==selected)==(int(i)==nav_selected_))continue;
        lv_obj_set_style_bg_color(nav_[i],aurora::rgb(i==selected?0x314441:bg),0);
        lv_obj_set_style_border_width(nav_[i],aurora::light&&i==selected?1:0,0);
        if(aurora::light&&i==selected){lv_obj_set_style_border_color(nav_[i],lv_color_hex(aurora::outline(0x314441)),0);lv_obj_set_style_border_post(nav_[i],true,0);}
        for(unsigned child=1;child<3;++child)
            lv_obj_set_style_text_color(lv_obj_get_child(nav_[i],child),aurora::rgb(i==selected?teal:muted),0);
    }
    nav_selected_=int(selected);nav_theme_=theme;
    auto title = [&](const std::string& t, const std::string& sub) {
        label(content_, 20, 12, w - 40, t, 28);
        label(content_, 20, 51, w - 40, sub, 16, muted);
    };
    auto primary = [&](const std::string& t, bool enabled = true) {
        auto* b = button(content_, 16, 250, w - 32, 60, t, 1, this, clicked, teal);
        if (!enabled) lv_obj_add_state(b, LV_STATE_DISABLED);
        return b;
    };
    if(routine){render_routines(w);return;}
    if (page_ == Page::Home && ptt_!=Ptt::Off && ptt_!=Ptt::Idle){render_ptt(content_,w);return;}
    if (page_ == Page::Home && (s == dotdock::State::Idle || s == dotdock::State::Unpaired) && !listening_until_) {
        render_work_summary(w); return;
    }
    if(page_==Page::Allowance){render_allowance(w);return;}
    if (page_ == Page::Pairing){render_pairing_qa(w);return;}
    if(page_==Page::SiteHelp){
        label(content_,16,8,w-32,"Set up with your Dot",24);
        label(content_,16,41,w-32,"Scan this public setup guide.",16,muted,true);
#ifdef DOTDOCK_SETUP_GUIDE_URL
        constexpr std::string_view guide=DOTDOCK_SETUP_GUIDE_URL;
        auto* qr=lv_qrcode_create(content_);lv_qrcode_set_size(qr,172);lv_qrcode_set_dark_color(qr,lv_color_black());lv_qrcode_set_light_color(qr,lv_color_white());lv_qrcode_set_quiet_zone(qr,true);lv_obj_set_pos(qr,(w-172)/2,70);
        if(lv_qrcode_update(qr,guide.data(),static_cast<uint32_t>(guide.size()))!=LV_RESULT_OK){lv_obj_delete(qr);label(content_,16,86,w-32,"Open the DotDock repo setup guide.",18,orange,true);}
#else
        label(content_,16,104,w-32,"Open your DotDock repository docs/DOT-AGENT-SETUP.md on GitHub.",18,orange,true);
#endif
        label(content_,16,249,w-32,"Give the guide to your own Dot. Ask it to set up DotDock.",16,muted,true);
        const int bw=(w-40)/2;
        if(pairing_origin_.empty()){
            button(content_,16,308,bw,46,"Back",316,this,clicked);
            button(content_,24+bw,308,bw,46,"Enter Site",318,this,clicked,teal);
        }else{
            button(content_,16,308,bw,46,"Enter new Site",318,this,clicked,teal);
            button(content_,24+bw,308,bw,46,"Use saved Site",319,this,clicked);
        }
        return;
    }
    const auto site_address_panel=[&](const std::string& origin){
        auto* address=box(content_,16,81,w-32,118,surface,12);
        lv_obj_add_flag(address,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(address,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(address,LV_OBJ_FLAG_SCROLL_MOMENTUM);
        lv_obj_remove_flag(address,LV_OBJ_FLAG_SCROLL_ELASTIC);
        lv_obj_set_scroll_dir(address,LV_DIR_VER);
        lv_obj_set_scrollbar_mode(address,LV_SCROLLBAR_MODE_AUTO);
        lv_obj_set_style_width(address,3,LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_color(address,aurora::rgb(teal),LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_opa(address,LV_OPA_COVER,LV_PART_SCROLLBAR);
        label(address,8,8,w-56,origin,16,teal,true);
    };
    if(page_==Page::SiteLinkReview){
        label(content_,16,8,w-32,"Is this your Dot's Site?",24);
        label(content_,16,47,w-32,"Review the address. Scroll if needed.",16,muted,true);
        site_address_panel(pairing_origin_);
        label(content_,16,209,w-32,"Only continue if your own Dot gave you this exact Site. If this dock belonged to someone else, set up a new Site instead.",16,muted,true);
        const int bw=(w-40)/2;
        button(content_,16,308,bw,46,"Change Site",314,this,clicked,teal);
        auto* proceed=button(content_,24+bw,308,bw,46,"Pair my Site",306,this,clicked);
        if(!wifi_ready_||!pairing_action_||durable_device_link_)lv_obj_add_state(proceed,LV_STATE_DISABLED);
        return;
    }
    if(page_==Page::SiteEntry){
        label(content_,16,8,w-32,"New account Site",24);
        label(content_,16,42,w-32,site_error_.empty()?"Enter your Dot's exact HTTPS Site.":site_error_,16,site_error_.empty()?muted:orange);
        auto* input=lv_textarea_create(content_);lv_obj_set_align(input,LV_ALIGN_TOP_LEFT);lv_obj_set_pos(input,16,70);lv_obj_set_size(input,w-32,44);
        lv_textarea_set_one_line(input,true);lv_textarea_set_max_length(input,160);
        lv_textarea_set_accepted_chars(input,"abcdefghijklmnopqrstuvwxyz0123456789-.:/");
        lv_textarea_set_text(input,site_draft_.c_str());
        lv_textarea_set_cursor_pos(input,LV_TEXTAREA_CURSOR_LAST);
        lv_obj_add_event_cb(input,&DotDockHome::site_text_changed,LV_EVENT_VALUE_CHANGED,this);
        // LVGL keyboards default to BOTTOM_MID. All coordinates below are
        // content-local, so anchor TOP_LEFT before positioning. Keep every
        // valid URL character visible in one dedicated mode; never mutate
        // the system/Wi-Fi lower-case keyboard or add a close/submit key.
        static const char* const site_keys[]={
            "1","2","3","4","5","6","7","8","9","0","\n",
            "q","w","e","r","t","y","u","i","o","p","\n",
            "a","s","d","f","g","h","j","k","l","\n",
            "z","x","c","v","b","n","m","-",".","\n",
            ":","/",LV_SYMBOL_LEFT,LV_SYMBOL_RIGHT,LV_SYMBOL_BACKSPACE,""};
        static constexpr auto site_ctrl=[]{
            std::array<lv_buttonmatrix_ctrl_t,43> controls{};
            controls.fill(static_cast<lv_buttonmatrix_ctrl_t>(1|LV_BUTTONMATRIX_CTRL_CLICK_TRIG|LV_BUTTONMATRIX_CTRL_NO_REPEAT));
            return controls;
        }();
        auto* kb=lv_keyboard_create(content_);lv_obj_set_align(kb,LV_ALIGN_TOP_LEFT);
        lv_obj_set_pos(kb,4,120);lv_obj_set_size(kb,w-8,180);
        lv_obj_set_style_pad_all(kb,4,LV_PART_MAIN);
        lv_obj_set_style_pad_row(kb,3,LV_PART_MAIN);lv_obj_set_style_pad_column(kb,3,LV_PART_MAIN);
        lv_keyboard_set_map(kb,LV_KEYBOARD_MODE_USER_1,site_keys,site_ctrl.data());
        lv_keyboard_set_mode(kb,LV_KEYBOARD_MODE_USER_1);lv_keyboard_set_textarea(kb,input);
        const int bw=(w-40)/2;
        button(content_,16,308,bw,46,"Cancel",316,this,clicked);
        button(content_,24+bw,308,bw,46,"Review",315,this,clicked,teal);
        return;
    }
    if(page_==Page::SiteReview){
        label(content_,16,8,w-32,"Confirm new Site",24);
        label(content_,16,47,w-32,"Review the address. Scroll if needed.",16,muted,true);
        site_address_panel(site_draft_);
        label(content_,16,209,w-32,"Use only the exact Site your own Dot gave you. Restart keeps Wi-Fi and display settings.",16,muted,true);
        if(!site_error_.empty())label(content_,16,278,w-32,site_error_,16,site_saving_?muted:orange,true);
        if(!site_saving_){const int bw=(w-40)/2;button(content_,16,308,bw,46,"Back",316,this,clicked);button(content_,24+bw,308,bw,46,"Use this Site",317,this,clicked,teal);}
        return;
    }
    if(page_==Page::UnlinkConfirm){
        label(content_,16,12,w-32,unlink_ui_==UnlinkUi::None?"Unlink your Dot":"Unlinking your Dot",25);
        if(unlink_ui_==UnlinkUi::None){
            label(content_,16,68,w-32,"This removes the current account and revokes this device's access. Wi-Fi and display settings stay.",18,muted,true);
            label(content_,16,170,w-32,"A new secure link is required before account information is available again.",16,muted,true);
            button(content_,16,230,w-32,48,"Unlink account",313,this,clicked,orange);
            button(content_,16,290,w-32,48,"Cancel",312,this,clicked);
        }else if(unlink_ui_==UnlinkUi::Failed){
            label(content_,16,85,w-32,"Could not save the unlink request. Account access is hidden. Retry to finish.",20,muted,true);
            button(content_,16,240,w-32,48,"Retry unlink",313,this,clicked,teal);
        }else{
            label(content_,16,85,w-32,"Account data is hidden. Waiting for secure revocation before removing the local link.",20,muted,true);
            label(content_,16,205,w-32,wifi_ready_?"Finishing automatically…":"Wi-Fi is required to finish.",16,muted,true);
            if(!wifi_ready_&&open_wifi_)button(content_,16,260,w-32,48,"Set up Wi-Fi",305,this,clicked);
        }
        return;
    }
    if (page_ == Page::Work || page_ == Page::Completed) {render_activity(w,page_==Page::Completed);return;}
    if (page_ == Page::Blockers) {render_needs_you(w);return;}
    if (page_ == Page::ItemDetail) {render_item_detail(w);return;}
    if (page_ == Page::Reminders || page_ == Page::Actions) {render_attention(w,page_==Page::Reminders);return;}
    if (page_ == Page::Updates) {render_catchup(w);return;}
    if (page_ == Page::Daily || page_ == Page::ReportDetail) { render_daily(w,page_ == Page::ReportDetail);return; }

    if(page_==Page::SoftwareUpdate){render_software_update(w);return;}
    if (page_ == Page::DisplaySettings || page_==Page::ScreenTimeout || page_==Page::TextSize||page_==Page::IdleCategories||page_==Page::IdleDelay){
        render_display_preferences(w);return;
    }
    if (page_ == Page::Work || page_ == Page::Completed) {render_activity(w,page_==Page::Completed);return;}
    if (page_ == Page::Blockers) {render_needs_you(w);return;}
    if (page_ == Page::ItemDetail) {render_item_detail(w);return;}
    if (page_ == Page::Reminders || page_ == Page::Actions) {render_attention(w,page_==Page::Reminders);return;}
    if (page_ == Page::Updates) {render_catchup(w);return;}
    if (page_ == Page::Daily || page_ == Page::ReportDetail) { render_daily(w,page_ == Page::ReportDetail);return; }
    if (page_ == Page::Home) {
        halo_ = box(content_, w / 2 - 40, 0, 80, 80, bg, 40);
        lv_obj_set_style_border_width(halo_, 1, 0);
        lv_obj_set_style_border_color(halo_, aurora::rgb(accent_), 0);
        auto* face = box(content_, w / 2 - 31, 9, 62, 62, 0x2B4342, 23);
        eye_left_ = box(face, 15, 27, 9, 7, orange, 4);
        eye_right_ = box(face, 38, 27, 9, 7, orange, 4);
        std::string heading = "Hi, I'm " + name_ + ".", sub = "A little help for your workshop.",
                    cta = "Ask " + name_;
        if (listening_until_) {
            heading = "Let's try a question.";
            sub = "Demo listening. Microphone is off.";
            cta = "Use sample question";
        } else if (s == dotdock::State::Confirm) {
            heading = "Ready to ask?";
            sub = "You choose what leaves the device.";
            cta = "Send sample to " + name_;
        } else if (s == dotdock::State::Queued) {
            heading = "Your question is sent.";
            sub = "Waiting for " + name_ + " to reply.";
            cta = "Waiting for reply";
        } else if (s == dotdock::State::Ready) {
            heading = visible ? "Here's your workshop." : "An update just for you.";
            sub = visible ? "A small check-in. A clearer next step."
                          : "Your reply stays private until you open it.";
            cta = visible ? "Ask another question" : "Open private update";
        } else if (s == dotdock::State::Failed) {
            heading = "Let's try that again.";
            sub = "No reply this time. You're in control.";
            cta = "Try again";
        } else if (s == dotdock::State::Expired) {
            heading = "Time for a fresh update.";
            sub = "That reply has expired.";
            cta = "Ask for an update";
        } else if (s == dotdock::State::Unpaired) {
            sub = "Your assistant, when you're ready to link.";
            cta = "Link your Dot first";
        }
        label(content_, 16, 88, w - 32, heading, 24, text, true);
        label(content_, 20, 124, w - 40, note_.empty() ? sub : note_, 16, muted, true);
        auto* card = box(content_, 16, 168, w - 32, 74, surface, 18);
        if (s == dotdock::State::Ready && !visible) {
            label(card, 16, 12, w - 64, "Private workshop update", 16);
            label(card, 16, 39, w - 64, "Only shown when you tap Open.", 16, muted);
        } else if (listening_until_ || s == dotdock::State::Confirm ||
                   s == dotdock::State::Queued) {
            label(card, 16, 10, w - 64, "SAMPLE QUESTION", 16, orange);
            label(card, 16, 35, w - 64, "How's the workshop looking?", 16);
        } else if (s == dotdock::State::Failed || s == dotdock::State::Expired) {
            label(card, 16, 12, w - 64, "Nothing was done on your behalf.", 16);
            label(card, 16, 39, w - 64, "Tap below when you're ready.", 16, muted);
        } else if (s == dotdock::State::Idle&&ptt_live_&&!status_linked_) {
            label(card,14,10,w-60,"Account usage not connected",16,muted);
            label(card,14,36,w-60,"Ask Dot for a view.",16,text);
        } else if (s == dotdock::State::Idle) {
            const auto u = usage_.state(os::now_ms());
            if (u == dotdock::UsageGlance::State::Fresh) {
                label(card, 14, 7, w - 60, usage_.label()+(status_linked_?"":" / Demo"),16,muted);
                const auto tint=usage_.percent()<=15?orange:teal;
                label(card,14,28,132,std::to_string(usage_.percent())+"% left",24,tint);
                label(card,150,35,w-196,"Reset "+usage_.reset_label(os::now_ms()),16,text,true);
                box(card,14,62,w-60,5,line,3);
                if (usage_.percent()>0) box(card,14,62,(w-60)*usage_.percent()/100,5,tint,3);
            } else if (u == dotdock::UsageGlance::State::Stale) {
                label(card,14,10,w-60,usage_.label()+(status_linked_?"":" / Demo"),16,muted);
                label(card,14,36,w-60,"Stale - refresh needed",16,orange);
            } else {
                label(card,14,10,w-60,status_linked_?"Usage unavailable":"Usage unavailable / Demo",16,muted);
                label(card,14,36,w-60,"No current limit available",16,text);
            }
        } else if (s == dotdock::State::Unpaired) {
            label(card,14,10,w-60,"Usage not linked",16,muted);
            label(card,14,36,w-60,"No account usage available",16,text);
        } else {
            label(card, 16, 10, w - 64,
                  visible                         ? "Printer 68%  /  9 min left"
                  : s == dotdock::State::Unpaired ? "Your workbench"
                                                  : "Sample print",
                  16, orange);
            label(card, 16, 35, w - 64,
                  visible                         ? "Next: check calibration"
                  : s == dotdock::State::Unpaired ? "Local tools are ready to use."
                                                  : "68% complete / 9 min left",
                  16, text);
            if (s != dotdock::State::Unpaired) progress(card, 16, 61, w - 64, 68);
        }
        auto* b = primary(cta, s != dotdock::State::Queued && s != dotdock::State::Unpaired);
        if (s == dotdock::State::Idle) mic(b, 27, 13);
#ifdef DOTDOCK_SYNTHETIC_DEMO
        label(content_, 16, 318, w - 32, ptt_==Ptt::Idle?(ptt_live_?"Tap Ask to speak to Dot.":"Tap Ask to test phone voice."):"Demo: mic off; no live Dot.", 16, muted, true);
#else
        label(content_, 16, 318, w - 32, "Local apps are ready to use.", 16, muted, true);
#endif
    } else if (page_ == Page::Apps || page_==Page::ManageApps) {
        render_apps(w,page_==Page::ManageApps);
    } else if (page_ == Page::Cost) {
        title("Print cost", "A local material estimate.");
        auto* c = box(content_, 16, 96, w - 32, 129, surface);
        char value[48];
        std::snprintf(value, sizeof(value), "$%.2f", grams_ * 24.0 / 1000);
        label(c, 18, 15, w - 68, value, 40, teal);
        label(c, 18, 72, w - 68, std::to_string(grams_) + " g  at  $24 / kg", 16, muted);
        button(content_, 16, 246, (w - 48) / 2, 54, "- 25 g", 212, this, clicked);
        button(content_, 32 + (w - 48) / 2, 246, (w - 48) / 2, 54, "+ 25 g", 211, this, clicked);
        label(content_, 20, 317, w - 40, "Material only; excludes power and time.", 16, muted);
    } else if (page_ == Page::Timer) {
        title("A little focus", "One thing at a time.");
        const auto current=os::now_ms();const auto remain=timer_until_>current?(timer_until_-current+999)/1000:0;
        char value[24];
        std::snprintf(value, sizeof(value), "%02llu:%02llu",
                      static_cast<unsigned long long>(remain / 60),
                      static_cast<unsigned long long>(remain % 60));
        timer_value_=label(content_, 20, 120, w - 40, value, 64, teal, true);
        auto* control=button(content_, 16, 246, w - 32, 56, timer_until_ ? "Stop timer" : "Start five minutes",
               213, this, clicked, teal);
        timer_button_label_=lv_obj_get_child(control,0);timer_last_seconds_=remain;timer_last_running_=timer_until_!=0;
        label(content_, 20, 317, w - 40, "Local focus timer.", 16, muted);
    } else if (page_ == Page::MessageUpdates) {
        title("Updates", "A quiet place for things worth knowing.");
        if (s == dotdock::State::Ready) {
            auto* a = button(content_, 16, 104, w - 32, 116, "", 401, this, clicked);
            label(a, 18, 17, w - 68, "Workshop update", 24);
            label(a, 18, 57, w - 68, "Private reply. Tap to open.", 16, muted);
        } else {
            auto* c = box(content_, 16, 104, w - 32, 116, surface);
            label(c, 18, 17, w - 68, "All quiet for now", 24);
            label(c, 18, 57, w - 68, "Ask " + name_ + " for a sample update.", 16, muted);
        }
        label(content_, 20, 266, w - 40, "Private details stay off the idle screen.", 16, teal);
    } else if (page_ == Page::Settings) {
        title("Settings",build_version_.empty()?"Simple choices. Private by default.":"Build "+build_version_+(read_software_update_?"  ·  Swipe for more":""));
        const bool has_display=bool(read_display_preferences_);
        if(read_software_update_){
            auto* list=box(content_,16,78,w-32,268,bg,0);
            settings_list_=list;
            lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_remove_flag(list,LV_OBJ_FLAG_SCROLL_MOMENTUM);
            lv_obj_remove_flag(list,LV_OBJ_FLAG_SCROLL_ELASTIC);
            lv_obj_set_scroll_dir(list,LV_DIR_VER);
            lv_obj_set_scrollbar_mode(list,LV_SCROLLBAR_MODE_ON);
            lv_obj_set_style_width(list,3,LV_PART_SCROLLBAR);
            lv_obj_set_style_bg_color(list,aurora::rgb(teal),LV_PART_SCROLLBAR);
            lv_obj_set_style_bg_opa(list,LV_OPA_COVER,LV_PART_SCROLLBAR);
            int pos=0;
            auto item=[&](const std::string& title,unsigned id){
                button(list,0,pos,w-40,50,title,id,this,clicked);pos+=60;
            };
            item(aurora::light?"Theme: Light (tap to switch)":"Theme: Dark (tap to switch)",304);
            item("Display name: "+name_,302);
            if(has_display)item("Display controls",820);
            if(open_wifi_)item(wifi_ready_?"Wi-Fi: Connected":"Set up Wi-Fi",305);
            item("Connection details",303);
            item("Software update",860);
            lv_obj_update_layout(list);
            if(settings_restore_y_>0)lv_obj_scroll_to_y(list,settings_restore_y_,LV_ANIM_OFF);
            return;
        }

        button(content_,16,has_display?80:86,w-32,has_display?44:54,aurora::light?"Theme: Light (tap to switch)":"Theme: Dark (tap to switch)",304,this,clicked);
        button(content_,16,has_display?131:151,w-32,has_display?44:48,"Display name: "+name_,302,this,clicked);
        if(has_display)button(content_,16,182,w-32,44,"Display controls",820,this,clicked);
#ifdef DOTDOCK_SYNTHETIC_DEMO
        if(!status_linked_&&!ptt_live_)button(content_,16,has_display?233:207,w-32,has_display?44:48,std::string("Demo reply: ")+profile_name(profile_),301,this,clicked);
        else label(content_,18,has_display?243:217,w-36,ptt_live_?"Voice: supervised test":"Voice: not paired",16,muted);
#else
        if(open_wifi_)button(content_,16,has_display?233:207,w-32,has_display?44:48,wifi_ready_?"Wi-Fi: Connected":"Set up Wi-Fi",305,this,clicked);
        else label(content_, 20, has_display?243:215, w - 40, "Dot connection is not configured.", 16, muted);
#endif
        button(content_,16,has_display?284:262,w-32,has_display?44:48,"Connection details",303,this,clicked);
        if(!has_display)label(content_,20,321,w-40,"No account credentials on this device.",16,teal);
    } else if (page_ == Page::Generated) {
        auto view_title = opened_app_>=0?saved_apps_[opened_app_].title:generated_.title();
#ifdef DOTDOCK_SYNTHETIC_DEMO
        if (view_title.starts_with("SAMPLE: ")) view_title.erase(0, 8);
#endif
        label(content_,20,12,w-40,view_title.empty()?"View unavailable":view_title,28);
        const bool snapshot=opened_app_>=0;
        const bool offer=app_offer_until_&&!pending_app_.spec.empty();
        const bool audioPending=!snapshot&&native_audio_gesture_&&durable_voice_ui_==DurableVoiceUi::WaitingNative&&
            (native_reply_audio_==NativeReplyAudio::Waiting||native_reply_audio_==NativeReplyAudio::Playing);
        bool saved=false;if(offer)for(const auto& a:saved_apps_)if(a.spec==pending_app_.spec&&a.issued==pending_app_.issued){saved=true;break;}
        const bool audioNote=!snapshot&&native_reply_audio_!=NativeReplyAudio::None;
        if(snapshot){
            const auto& saved=saved_apps_[opened_app_];
            const auto stamp=dotdock::utc_string(saved.issued/1000);
            label(content_,20,49,w-40,"Snapshot · "+stamp.substr(0,16)+"Z",16,muted);
        }
        const auto y=snapshot?80:55;
        const bool footer=snapshot||offer||audioPending||audioNote;
        auto* area=box(content_,16,y,w-32,footer?(258-y):263,bg,0);
        generated_body_=area;generated_rendered_id_=generated_.view_id();
        lv_obj_add_flag(area,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(area,LV_DIR_VER);
        if(snapshot&&generated_.title().empty())label(area,4,16,w-40,"Snapshot expired or clock unavailable. Ask Dot again for a fresh view.",16,muted);
        else generated_.render(area);
        lv_obj_set_scrollbar_mode(area,LV_SCROLLBAR_MODE_AUTO);lv_obj_update_layout(area);
        if(generated_scroll>0)lv_obj_scroll_to_y(area,generated_scroll,LV_ANIM_OFF);
        if(snapshot||offer){
            const int sw=audioPending?((w-40)*3/5):w-32;
            auto* b=button(content_,16,276,sw,46,snapshot?"Remove from Apps":saved?"Saved to Apps":"Save to Apps",snapshot?894:893,this,clicked,snapshot||saved?surface:teal);
            if(apps_busy_||saved)lv_obj_add_state(b,LV_STATE_DISABLED);
            if(audioPending)button(content_,24+sw,276,w-40-sw,46,native_reply_audio_==NativeReplyAudio::Playing?"Stop audio":"Skip audio",896,this,clicked,surface);
        }else if(audioPending)button(content_,16,276,w-32,46,native_reply_audio_==NativeReplyAudio::Playing?"Stop audio":"Skip audio",896,this,clicked,surface);
        // Persistent result status and audio independently: never label a
        // completed/denied transfer as still pending.
        if(footer){
            std::string note;
            if(snapshot)note=apps_note_.empty()?"Saved only · ask again to refresh":apps_note_;
            else if(!apps_note_.empty())note=apps_note_;
            else if(saved)note="Saved to Apps";
            else if(offer)note="Public snapshot · save locally";
            else if(audioNote)note="Answer loaded";
            if(!snapshot){
                const char* audio=native_reply_audio_==NativeReplyAudio::Waiting?"Audio pending":native_reply_audio_==NativeReplyAudio::Playing?"Playing audio":native_reply_audio_==NativeReplyAudio::Skipped?"Audio skipped":native_reply_audio_==NativeReplyAudio::Unavailable?"Audio unavailable":native_reply_audio_==NativeReplyAudio::Complete?"Audio complete":"";
                // Two short independent lines, no action obscured.
                if(*audio){label(content_,20,326,w-40,audio,14,muted,true);if(!note.empty())label(content_,20,343,w-40,note,12,muted,true);}
                else if(!note.empty())label(content_,20,327,w-40,note,14,muted,true);
            }else label(content_,20,327,w-40,note,14,muted,true);
        }else if(lv_obj_get_scroll_bottom(area)>0)label(content_,20,323,w-40,"Swipe up for more",16,muted,true);
    } else {
        title("Connection details", "Advanced status");
#ifdef DOTDOCK_APPLIANCE_DURABLE
        label(content_,20,96,w-40,wifi_ready_?"Wi-Fi: Connected":"Wi-Fi: Disconnected",20,wifi_ready_?teal:muted);
        label(content_,20,137,w-40,durable_device_link_?"Dot: Linked":site_selector_&&pairing_origin_.empty()?"Dot: Choose account Site":pairing_action_?"Dot: Not linked":"Dot: Security setup required",18,muted);
        if(!durable_device_link_&&site_selector_){label(content_,20,175,w-40,"Selected Site",16,muted);auto* selected=label(content_,20,197,w-40,pairing_origin_.empty()?"No Site chosen":pairing_origin_,16,teal);lv_label_set_long_mode(selected,LV_LABEL_LONG_DOT);lv_obj_set_height(selected,48);}
        else{label(content_,20,179,w-40,status_linked_?"Dashboard: Live":"Dashboard: Not synced",16,muted);label(content_,20,218,w-40,durable_device_link_?"Voice: Linked":"Voice: Offline",16,muted);}
        if(durable_pairing_&&durable_device_link_)button(content_,16,265,w-32,48,"Unlink account",311,this,clicked);
        else if(site_selector_){
            if(wifi_ready_)button(content_,16,251,w-32,46,"Link your Dot",314,this,clicked,teal);
            else if(!wifi_ready_)button(content_,16,251,w-32,46,"Set up Wi-Fi",305,this,clicked);
            button(content_,16,303,w-32,46,"Change account Site",314,this,clicked);
        }
        else if(durable_pairing_&&wifi_ready_)button(content_,16,265,w-32,48,"Link your Dot",306,this,clicked,teal);
        else label(content_,20,265,w-40,!pairing_action_?"Secure device setup must be completed before linking.":"Connect Wi-Fi to link your Dot.",16,muted);
#else
        label(content_,20,104,w-40,status_linked_?"Owner status: linked":"Owner status: not linked",20,teal);
        label(content_,20,153,w-40,durable_device_link_||ptt_live_?"Voice: linked":"Voice: offline",16,muted);
        label(content_,20,194,w-40,status_linked_?"Read-only dashboard. No external actions.":"Local examples only. No external actions.",16,muted);
        label(content_,20,271,w-40,"Theme is local to this device.",16,teal);
#endif
    }
}
}  // namespace wisp::shell
