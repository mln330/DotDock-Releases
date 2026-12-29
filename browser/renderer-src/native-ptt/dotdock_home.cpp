#include "wisp/shell/dotdock_home.hpp"
#include "wisp/shell/dotdock_palette.hpp"
#include "jost-fonts.inc"

#include <algorithm>
#include <cstdio>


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
    clear_ptt_view();if(!status_linked_){if(!work_demo_) { work_items_.clear();work_available_=false; }if(!completed_demo_){completed_items_.clear();completed_available_=false;}if(!reports_demo_) {daily_reports_.clear();reports_available_=false;}if(!attention_demo_){reminders_.clear();actions_.clear();attention_available_=false;}}ptt_live_=mode==2;if(ptt_badge_)lv_label_set_text(ptt_badge_,ptt_live_?"Test":status_linked_?"Live":"Demo");ptt_=mode==1||mode==2?Ptt::Idle:Ptt::Off; shown_key_.clear(); if(root_)refresh();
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
Result<void> DotDockHome::show_view(std::string_view spec) {
#ifndef DOTDOCK_SYNTHETIC_DEMO
    (void)spec;
    return Result<void>::err(ErrorCode::Unsupported, "Owner-authorized live views are not enabled");
#else
    auto result = generated_.load(spec);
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
    usage_track_ = box(root_, 185, 46, width_ - 200, 6, line, 3);
    usage_fill_ = box(usage_track_, 0, 0, 1, 6, teal, 3);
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
    attention_available_=true;attention_demo_=true;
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
    static_cast<DotDockHome*>(lv_event_get_user_data(e))->action(id);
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
void DotDockHome::action(unsigned id) {
    const auto now = fixture_now();
    if (id >= 100 && id <= 103) {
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
#ifndef DOTDOCK_SYNTHETIC_DEMO
        // Only this on-device Apps button selects the fixed literal. No session or network operation.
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
    else if (id == 213)
        timer_until_ = timer_until_ ? 0 : os::now_ms() + 5 * 60 * 1000;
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
    if(status_linked_&&status_until_&&ms>=status_until_){status_until_=0;detail_title_.clear();detail_id_=0;work_items_.clear();completed_items_.clear();completed_available_=false;daily_reports_.clear();reminders_.clear();actions_.clear();work_available_=reports_available_=attention_available_=false;usage_.clear();shown_key_.clear();}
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
                            ":" + std::to_string(page_ == Page::Timer ? ms / 1000 : 0) + ":"+std::to_string(int(ptt_))+":"+ptt_transcript_+":"+std::to_string(ptt_error_) +
                            (page_ == Page::Home && session_.state() == dotdock::State::Idle && !listening_until_ ? ":"+usage_.render_key(ms) : "");
    if (key != shown_key_) {
        shown_key_ = key;
        render();
    }
    if (halo_) lv_obj_set_style_border_opa(halo_, static_cast<lv_opa_t>(100 + (ms / 40) % 100), 0);
    if (eye_left_ && eye_right_) {
        const int h = (ms % 5000 > 4800) ? 3 : 7;
        lv_obj_set_height(eye_left_, h);
        lv_obj_set_height(eye_right_, h);
    }
}

void DotDockHome::refresh_header(uint64_t now) {
    if(!usage_label_ || !usage_fill_) return;
    bool fresh=false, cached=false, low=false; unsigned pct=0; std::string title="Usage not linked";
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if(status_linked_||!ptt_live_) {
        const auto state=usage_.state(now);
        if(state==dotdock::UsageGlance::State::Fresh) { fresh=true; pct=usage_.percent(); low=pct<=15; title="Codex "+std::to_string(pct)+"%"+(status_linked_?" left":" / demo"); }
        else if(state==dotdock::UsageGlance::State::Stale) {
            if(usage_.reset_elapsed(now)) title="Usage refresh needed";
            else if(status_linked_){cached=true;pct=usage_.percent();title="Codex "+std::to_string(pct)+"% "+std::to_string(usage_.observed_age_seconds(now)/60)+"m ago";}
            else title="Usage stale / demo";
        }
        else title="Usage unavailable";
    }
#endif
    lv_label_set_text(usage_label_,title.c_str());
    lv_obj_set_style_text_color(usage_label_,aurora::rgb(low?orange:muted),0);
    if((fresh||cached) && pct>0) { lv_obj_remove_flag(usage_fill_,LV_OBJ_FLAG_HIDDEN); lv_obj_set_width(usage_fill_,std::max(1,(width_-200)*int(pct)/100)); lv_obj_set_style_bg_color(usage_fill_,aurora::rgb(cached?muted:low?orange:teal),0); }
    else lv_obj_add_flag(usage_fill_,LV_OBJ_FLAG_HIDDEN);
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if(needs_count()>0) lv_obj_remove_flag(blocker_dot_,LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(blocker_dot_,LV_OBJ_FLAG_HIDDEN);
#else
    lv_obj_add_flag(blocker_dot_,LV_OBJ_FLAG_HIDDEN);
#endif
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
    const bool attention=attention_visible(),feed=available||attention,complete=available&&attention;
    const bool daily=reports_visible()&&!daily_reports_.empty();
    const Reminder* urgent=nullptr;if(attention)for(const auto& r:reminders_)if(r.urgency==2){urgent=&r;break;}
    auto* hero=button(content_,14,4,w-28,120,"",urgent?640:603,this,clicked,urgent?0x3A3028:0x202F31);
    lv_obj_set_style_radius(hero,20,0);
    std::string topic=brief_hour_<12?"Morning brief":brief_hour_>=17?"Evening brief":"Daily brief";
    if(daily) {
        std::string source=daily_reports_.front().title;
        for(auto& c:source)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        if(source.find("morning")!=std::string::npos)topic="Morning brief";
        else if(source.find("evening")!=std::string::npos)topic="Evening brief";
    }
    auto* title=label(hero,14,13,w-115,urgent?"Reminder due":topic,24,urgent?orange:text);
    lv_label_set_long_mode(title,LV_LABEL_LONG_DOT);
    auto* summary=label(hero,14,48,w-116,urgent?urgent->title:daily?daily_reports_.front().summary:"Reports not synced",16,urgent?orange:muted);
    lv_obj_set_height(summary,65);lv_label_set_long_mode(summary,LV_LABEL_LONG_WRAP);
    avatar(hero,w-103,24,waiting>0,status_linked_||ptt_live_);
    label(hero,w-51,90,22,">",20,urgent?orange:teal,true);
    auto* work=button(content_,14,132,w-28,87,"",601,this,clicked,surface);
    label(work,14,8,w-122,"ACTIVE WORK",16,teal);
    auto* count=label(work,w-119,8,76,available?std::to_string(active)+" active":"",16,muted);
    lv_obj_set_style_text_align(count,LV_TEXT_ALIGN_RIGHT,0);
    unsigned previewed=0;
    if(available)for(const auto& e:work_items_)if(!e.blocked&&previewed<2){
        const bool more=previewed==1&&active>2;
        const int y=30+25*previewed;
        if(previewed)box(work,14,y-2,w-56,1,line,0);
        box(work,14,y+8,6,6,teal,3);
        auto* row=label(work,27,y,w-(more?113:70),e.title,16,text);
        lv_label_set_long_mode(row,LV_LABEL_LONG_DOT);lv_obj_set_height(row,21);
        if(more){auto* n=label(work,w-83,y,42,"+"+std::to_string(active-2),16,teal);
            lv_obj_set_style_text_align(n,LV_TEXT_ALIGN_RIGHT,0);}
        ++previewed;
    }
    if(!previewed)label(work,14,34,w-57,available?"All caught up":"Activity not synced",16,text);
    const bool alert=feed&&waiting>0;
    auto* blocked=button(content_,14,226,w-28,60,"",602,this,clicked,alert?0x3A3028:surface);
    label(blocked,14,6,w-95,"Needs you",20,alert?orange:teal);
    std::string sub=!feed?"Attention not synced":waiting?std::to_string(waiting)+(complete?"":"+")+(waiting==1&&complete?" item to review":" items to review"):complete?"Nothing needs you":"Attention partly synced";
    label(blocked,14,32,w-96,sub,16,muted);
    label(blocked,w-56,20,28,">",24,alert?orange:teal,true);
    const bool canTalk=session_.state()!=dotdock::State::Unpaired&&(!status_linked_||ptt_live_);
    auto* ask=button(content_,14,300,w-28,49,"",1,this,clicked,canTalk?teal:0x4A515A);
    lv_obj_set_style_radius(ask,23,0);
    label(ask,53,8,w-90,canTalk?"Talk to "+name_:status_linked_?"Voice offline":"Link your Dot",24,canTalk?bg:muted,true);
    if(canTalk)mic(ask,24,10);else lv_obj_add_state(ask,LV_STATE_DISABLED);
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
        auto* t=label(card,34,7,w-101,title,20,text);
        lv_label_set_long_mode(t,LV_LABEL_LONG_DOT);lv_obj_set_height(t,28);
        auto* d=label(card,34,37,w-112,detail,16,needs?orange:muted);
        lv_label_set_long_mode(d,LV_LABEL_LONG_DOT);lv_obj_set_height(d,23);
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
        auto* summary=label(body,13,12,w-66,report.summary,16,teal);
        lv_label_set_long_mode(summary,LV_LABEL_LONG_WRAP);lv_obj_set_height(summary,LV_SIZE_CONTENT);
        lv_obj_update_layout(summary);
        auto* detail_text=label(body,13,24+lv_obj_get_height(summary),w-66,report.detail,16,text);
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
    int y=0;unsigned i=0;for(const auto& report:daily_reports_){auto* card=button(list,0,y,w-32,72,"",610+i++,this,clicked);auto* t=label(card,13,8,w-86,report.title,20,text);lv_label_set_long_mode(t,LV_LABEL_LONG_DOT);lv_obj_set_height(t,28);auto* summary=label(card,13,41,w-86,report.summary,16,muted);lv_label_set_long_mode(summary,LV_LABEL_LONG_DOT);lv_obj_set_height(summary,22);label(card,w-76,23,35,">",24,muted,true);y+=80;}
}


bool DotDockHome::attention_visible() const {return attention_available_&&(attention_demo_?!ptt_live_&&!status_linked_:status_linked_);}
unsigned DotDockHome::action_due_count() const {return attention_visible()?static_cast<unsigned>(std::count_if(actions_.begin(),actions_.end(),[](const ActionItem& x){return x.due;})):0;}
unsigned DotDockHome::imminent_count() const {return attention_visible()?static_cast<unsigned>(std::count_if(reminders_.begin(),reminders_.end(),[](const Reminder& x){return x.urgency==2;})):0;}
unsigned DotDockHome::needs_count() const {return work_count(true)+action_due_count()+imminent_count();}
bool DotDockHome::set_attention_snapshot(std::vector<Reminder> reminders,std::vector<ActionItem> actions,bool synthetic){
 if(reminders.size()>12||actions.size()>12||(synthetic&&(ptt_live_||status_linked_))||(!synthetic&&!status_linked_))return false;
 const auto safe=[](const std::string& v,size_t max){if(v.empty()||v.size()>max)return false;for(size_t i=0;i<v.size();){unsigned char c=v[i];if(c<32||c==127)return false;if(c<128){++i;continue;}size_t bad=0,n=json_detail::utf8_sequence(v,i,&bad);if(!n)return false;i+=n;}return true;};
 for(const auto& r:reminders)if(!safe(r.title,64)||!safe(r.when,80)||r.urgency>2)return false;
 for(const auto& a:actions)if(!safe(a.title,64)||!safe(a.detail,140))return false;
 std::stable_sort(reminders.begin(),reminders.end(),[](const Reminder& a,const Reminder& b){return a.urgency>b.urgency;});
 std::stable_sort(actions.begin(),actions.end(),[](const ActionItem& a,const ActionItem& b){return a.due>b.due;});
 reminders_=std::move(reminders);actions_=std::move(actions);attention_demo_=synthetic;attention_available_=true;shown_key_.clear();if(root_)refresh();return true;
}
void DotDockHome::clear_attention_snapshot(){reminders_.clear();actions_.clear();attention_available_=false;shown_key_.clear();if(root_)refresh();}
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
 const bool att=attention_visible(),work=work_visible(),connected=att||work;
 label(content_,16,9,w-32,"Catch up",24);label(content_,16,44,w-32,connected?(attention_demo_||work_demo_?"Example inbox / demo":"Your items and updates"):"Inbox not synced",16,muted);
 auto row=[&](int y,const char* title,const std::string& sub,unsigned id,bool alert){auto* card=button(content_,16,y,w-32,62,"",id,this,clicked,alert?0x3A3028:surface);box(card,12,13,8,8,alert?orange:teal,4);label(card,28,5,w-96,title,20,alert?orange:text);auto* t=label(card,28,34,w-99,sub,16,muted);lv_label_set_long_mode(t,LV_LABEL_LONG_DOT);lv_obj_set_height(t,23);label(card,w-75,16,34,">",24,muted,true);};
 row(75,"Needs you",connected?(std::to_string(needs_count())+(att&&work?"":"+")+(needs_count()==1&&att&&work?" item needs attention":" items need attention")):"Not synced",602,needs_count()>0);
 row(143,"Reminders",att?std::to_string(reminders_.size())+" scheduled"+(imminent_count()?" / due now":""):"Not synced",640,imminent_count()>0);
 row(211,"Action items",att?std::to_string(actions_.size())+" open / "+std::to_string(action_due_count())+" due":"Not synced",641,action_due_count()>0);
 row(279,"Updates",session_.state()==dotdock::State::Ready?"1 unread update":"No new replies",642,false);
}
void DotDockHome::render_attention(int w,bool reminders){
 const bool att=attention_visible();label(content_,16,9,w-32,reminders?"Reminders":"Action items",24);label(content_,16,44,w-32,att?(attention_demo_?"Example items / demo":"Synced items"):"Feed not connected",16,muted);
 const auto count=reminders?reminders_.size():actions_.size();
 if(!att||!count){auto* card=box(content_,16,85,w-32,100,surface);label(card,14,12,w-60,att?"All clear":"Not synced",20);label(card,14,48,w-60,att?"Nothing on the list.":"Link your Dot to see your items.",16,muted);return;}
 auto* list=box(content_,16,78,w-32,228,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);
 int y=0;auto item=[&](const std::string& title,const std::string& sub,bool due,unsigned id){
     auto* card=button(list,0,y,w-32,70,"",id,this,clicked,due?0x3A3028:surface);
     box(card,12,13,8,8,due?orange:teal,4);
     auto* t=label(card,28,6,w-67,title,20,text);lv_label_set_long_mode(t,LV_LABEL_LONG_DOT);
     lv_obj_set_height(t,30);
     auto* d=label(card,28,38,w-94,sub,16,due?orange:muted);
     lv_label_set_long_mode(d,LV_LABEL_LONG_DOT);lv_obj_set_height(d,25);
     label(card,w-58,36,22,">",20,due?orange:teal,true);y+=78;
 };
 if(reminders){for(unsigned i=0;i<reminders_.size();++i){const auto& r=reminders_[i];item(r.title,r.when,r.urgency==2,740+i);}}
 else {for(unsigned i=0;i<actions_.size();++i){const auto& a=actions_[i];item(a.title,a.detail,a.due,720+i);}}
 button(content_,16,316,w-32,38,"Back to Inbox",102,this,clicked);
}
void DotDockHome::render_needs_you(int w){
 const bool connected=work_visible()||attention_visible();label(content_,16,9,w-32,"Needs you",24);label(content_,16,44,w-32,connected?std::to_string(needs_count())+((work_visible()&&attention_visible())?"":"+")+" items require attention":"Attention not synced",16,muted);
 if(!connected||!needs_count()){auto* card=box(content_,16,85,w-32,100,surface);label(card,14,12,w-60,connected&&(work_visible()&&attention_visible())?"All clear":"Not synced",20);label(card,14,48,w-60,connected&&(work_visible()&&attention_visible())?"No urgent items to review.":"Link to see your current reminders, blockers and actions.",16,muted);return;}
 auto* list=box(content_,16,78,w-32,230,bg,0);lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(list,LV_DIR_VER);int y=0;
 auto item=[&](const std::string& title,const std::string& kind,const std::string& detail,unsigned id){
    auto* card=button(list,0,y,w-32,92,"",id,this,clicked,0x3A3028);
    box(card,12,11,8,8,orange,4);
    auto* t=label(card,28,5,w-67,title,20,text);lv_label_set_long_mode(t,LV_LABEL_LONG_DOT);lv_obj_set_height(t,29);
    auto* k=label(card,28,35,w-94,kind,16,orange);lv_obj_set_height(k,23);
    auto* d=label(card,28,59,w-94,detail,16,muted);lv_label_set_long_mode(d,LV_LABEL_LONG_DOT);lv_obj_set_height(d,27);
    label(card,w-58,34,22,">",20,orange,true);y+=100;
 };
 if(attention_visible()){for(unsigned i=0;i<reminders_.size();++i){const auto& r=reminders_[i];if(r.urgency==2)item(r.title,"Reminder",r.when,740+i);}}
 if(work_visible()){for(unsigned i=0;i<work_items_.size();++i){const auto& e=work_items_[i];if(e.blocked)item(e.title,"Blocker",e.detail,700+i);}}
 if(attention_visible()){for(unsigned i=0;i<actions_.size();++i){const auto& a=actions_[i];if(a.due)item(a.title,"Action item",a.detail,720+i);}}
 button(content_,16,318,w-32,36,"All reminders & actions",102,this,clicked);
}


void DotDockHome::open_item(unsigned id) {
    // IDs identify only local read-only records. No external action or network request.
    std::string title;
    if(id>=700&&id<712&&work_visible()&&id-700<work_items_.size()&&
       (page_==Page::Work||(page_==Page::Blockers&&work_items_[id-700].blocked))) title=work_items_[id-700].title;
    else if(id>=720&&id<732&&attention_visible()&&id-720<actions_.size()&&
       (page_==Page::Actions||(page_==Page::Blockers&&actions_[id-720].due))) title=actions_[id-720].title;
    else if(id>=740&&id<752&&attention_visible()&&id-740<reminders_.size()&&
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
    }else if(detail_id_>=720&&detail_id_<732&&attention_visible()&&detail_id_-720<actions_.size()){
       const auto& e=actions_[detail_id_-720];if(e.title==detail_title_){title=e.title;detail=e.detail;kind=e.due?"ACTION ITEM / DUE":"ACTION ITEM";}
    }else if(detail_id_>=740&&detail_id_<752&&attention_visible()&&detail_id_-740<reminders_.size()){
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
      int th=lv_obj_get_height(t);auto* d=label(card,13,54+th,w-66,detail,16,muted);lv_label_set_long_mode(d,LV_LABEL_LONG_WRAP);lv_obj_set_height(d,LV_SIZE_CONTENT);lv_obj_update_layout(d);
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
    aurora::light=on;
    if(!root_)return;
    lv_obj_set_style_bg_color(root_,aurora::rgb(bg),0);
    lv_obj_set_style_bg_color(content_,aurora::rgb(bg),0);
    lv_obj_set_style_text_color(clock_,aurora::rgb(text),0);
    lv_obj_set_style_text_color(date_,aurora::rgb(muted),0);
    lv_obj_set_style_bg_color(usage_track_,aurora::rgb(line),0);
    lv_obj_set_style_bg_color(blocker_dot_,aurora::rgb(orange),0);
    if(ptt_badge_){lv_obj_set_style_bg_color(lv_obj_get_parent(ptt_badge_),aurora::rgb(0x393028),0);lv_obj_set_style_text_color(ptt_badge_,aurora::rgb(teal),0);}
    shown_key_.clear();refresh();
}
bool DotDockHome::light_theme() const {return aurora::light;}
void DotDockHome::set_brief_hour(unsigned hour){
    if(hour>23||hour==brief_hour_)return;
    bool changed=(brief_hour_<12)!=(hour<12)||(brief_hour_>=17)!=(hour>=17);
    brief_hour_=hour;if(changed){shown_key_.clear();if(root_)refresh();}
}
void DotDockHome::set_clock_text(std::string time,std::string date){if(time.empty()||time.size()>9||date.empty()||date.size()>18)return;for(unsigned char c:time)if(c<32||c>126)return;for(unsigned char c:date)if(c<32||c>126)return;host_clock_=true;if(clock_)lv_label_set_text(clock_,time.c_str());if(date_)lv_label_set_text(date_,date.c_str());}
void DotDockHome::set_status_link(bool active){if(status_linked_==active)return;status_linked_=active;clear_status_snapshot();if(ptt_badge_)lv_label_set_text(ptt_badge_,ptt_live_?"Test":active?"Live":"Offline");shown_key_.clear();if(root_)refresh();}
void DotDockHome::clear_status_snapshot(){status_until_=0;detail_title_.clear();detail_id_=0;work_items_.clear();completed_items_.clear();completed_available_=false;daily_reports_.clear();reminders_.clear();actions_.clear();work_available_=reports_available_=attention_available_=false;work_demo_=reports_demo_=attention_demo_=completed_demo_=false;usage_.clear();shown_key_.clear();if(root_)refresh();}
bool DotDockHome::apply_status_snapshot(std::string_view data,unsigned ttl_ms,unsigned age_seconds){
 if(!status_linked_||data.empty()||data.size()>7800||ttl_ms==0||ttl_ms>9000000||age_seconds>9000)return false;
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
 work_items_=std::move(work);completed_items_=std::move(completed);completed_available_=finished&&!finished->is_null();completed_demo_=false;reminders_=std::move(rem);actions_=std::move(act);daily_reports_=std::move(reports);usage_=std::move(live_usage);work_available_=!w->is_null();attention_available_=!r->is_null()&&!a->is_null();reports_available_=!d->is_null();work_demo_=attention_demo_=reports_demo_=false;status_until_=os::now_ms()+ttl_ms;report_index_=std::min(report_index_,daily_reports_.empty()?0u:static_cast<unsigned>(daily_reports_.size()-1));shown_key_.clear();if(root_)refresh();return true;
}

void DotDockHome::render() {
    halo_ = eye_left_ = eye_right_ = nullptr;
    generated_.detach();
    report_restore_y_=0;
    if(report_body_&&page_==Page::ReportDetail&&reports_visible()&&report_index_<daily_reports_.size()
       &&daily_reports_[report_index_].title==report_rendered_title_)report_restore_y_=lv_obj_get_scroll_y(report_body_);
    report_body_=nullptr;
    activity_restore_y_=activity_return_pending_?activity_return_y_:0;activity_return_pending_=false;
    if(activity_list_&&activity_rendered_page_==page_&&((page_==Page::Work&&work_visible())||(page_==Page::Completed&&completed_visible())))activity_restore_y_=lv_obj_get_scroll_y(activity_list_);
    activity_list_=nullptr;
    item_restore_y_=0;
    if(item_body_&&page_==Page::ItemDetail&&detail_id_==item_rendered_id_&&detail_title_==item_rendered_title_)item_restore_y_=lv_obj_get_scroll_y(item_body_);
    item_body_=nullptr;
    lv_obj_clean(content_);
    const int w = width_;
    const auto now = fixture_now();
    const auto s = session_.state();
    const bool visible = session_.visible(now) != nullptr;
    const unsigned selected =
        page_ == Page::Cost || page_ == Page::Timer || page_ == Page::Generated ? 1
        : page_ == Page::Details                                                ? 3
        : page_ == Page::Work || page_ == Page::Completed || page_ == Page::Daily || page_ == Page::ReportDetail ? 0
        : page_ == Page::ItemDetail ? ((detail_return_==Page::Work||detail_return_==Page::Completed)?0:2)
        : page_ == Page::Blockers || page_ == Page::Reminders || page_ == Page::Actions || page_ == Page::MessageUpdates ? 2
                                                                                : unsigned(page_);
    for (unsigned i=0;i<4;++i) {
        lv_obj_set_style_bg_color(nav_[i],aurora::rgb(i==selected?0x314441:bg),0);
        lv_obj_set_style_border_width(nav_[i],aurora::light&&i==selected?1:0,0);
        if(aurora::light&&i==selected){lv_obj_set_style_border_color(nav_[i],lv_color_hex(aurora::outline(0x314441)),0);lv_obj_set_style_border_post(nav_[i],true,0);}
        for(unsigned child=1;child<3;++child)
            lv_obj_set_style_text_color(lv_obj_get_child(nav_[i],child),aurora::rgb(i==selected?teal:muted),0);
    }
    auto title = [&](const std::string& t, const std::string& sub) {
        label(content_, 20, 12, w - 40, t, 28);
        label(content_, 20, 51, w - 40, sub, 16, muted);
    };
    auto primary = [&](const std::string& t, bool enabled = true) {
        auto* b = button(content_, 16, 250, w - 32, 60, t, 1, this, clicked, teal);
        if (!enabled) lv_obj_add_state(b, LV_STATE_DISABLED);
        return b;
    };
    if (page_ == Page::Home && ptt_!=Ptt::Off && ptt_!=Ptt::Idle){render_ptt(content_,w);return;}
    if (page_ == Page::Home && (s == dotdock::State::Idle || s == dotdock::State::Unpaired) && !listening_until_) {
        render_work_summary(w); return;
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
        } else if (s == dotdock::State::Idle&&ptt_live_) {
            label(card,14,10,w-60,"Account usage not connected",16,muted);
            label(card,14,36,w-60,"Ask Dot for a view.",16,text);
        } else if (s == dotdock::State::Idle) {
            const auto u = usage_.state(os::now_ms());
            if (u == dotdock::UsageGlance::State::Fresh) {
                label(card, 14, 7, w - 60, usage_.label()+" / Demo",16,muted);
                const auto tint=usage_.percent()<=15?orange:teal;
                label(card,14,28,132,std::to_string(usage_.percent())+"% left",24,tint);
                label(card,150,35,w-196,"Reset "+usage_.reset_label(os::now_ms()),16,text,true);
                box(card,14,62,w-60,5,line,3);
                if (usage_.percent()>0) box(card,14,62,(w-60)*usage_.percent()/100,5,tint,3);
            } else if (u == dotdock::UsageGlance::State::Stale) {
                label(card,14,10,w-60,usage_.label()+" / Demo",16,muted);
                label(card,14,36,w-60,"Stale - refresh needed",16,orange);
            } else {
                label(card,14,10,w-60,"Usage unavailable / Demo",16,muted);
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
    } else if (page_ == Page::Apps) {
        title("Your workbench", "Useful little tools, right here.");
        button(content_, 16, 94, w - 32, 64, "Print cost", 201, this, clicked);
        button(content_, 16, 174, w - 32, 64, "Focus timer", 202, this, clicked);
#ifdef DOTDOCK_SYNTHETIC_DEMO
        button(content_, 16, 247, w - 32, 57, "Material planner / Generated", 203, this, clicked);
#else
        button(content_, 16, 247, w - 32, 57, "Explore sample display", 203, this, clicked);
#endif
        button(content_,16,312,w-32,44,"Daily reports",603,this,clicked);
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
        const auto remain = timer_until_ > os::now_ms() ? (timer_until_ - os::now_ms()) / 1000 : 0;
        char value[24];
        std::snprintf(value, sizeof(value), "%02llu:%02llu",
                      static_cast<unsigned long long>(remain / 60),
                      static_cast<unsigned long long>(remain % 60));
        label(content_, 20, 120, w - 40, value, 64, teal, true);
        button(content_, 16, 246, w - 32, 56, timer_until_ ? "Stop timer" : "Start five minutes",
               213, this, clicked, teal);
        label(content_, 20, 317, w - 40, "Local timer. No sound in this demo.", 16, muted);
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
        title("Make it yours", "Simple choices. Private by default.");
        button(content_,16,86,w-32,54,aurora::light?"Theme: Light (tap to switch)":"Theme: Dark (tap to switch)",304,this,clicked);
        button(content_,16,151,w-32,48,"Display name: "+name_,302,this,clicked);
#ifdef DOTDOCK_SYNTHETIC_DEMO
        if(!status_linked_&&!ptt_live_)button(content_,16,207,w-32,48,std::string("Demo reply: ")+profile_name(profile_),301,this,clicked);
        else label(content_,18,217,w-36,ptt_live_?"Voice: supervised test":"Voice: not paired",16,muted);
#else
        label(content_, 20, 215, w - 40, "Dot connection is not configured.", 16, muted);
#endif
        button(content_, 16, 262, w - 32, 48, "Connection details", 303, this, clicked);
        label(content_, 20, 321, w - 40, "No account credentials on this device.", 16, teal);
    } else if (page_ == Page::Generated) {
        auto view_title = generated_.title();
#ifdef DOTDOCK_SYNTHETIC_DEMO
        if (view_title.starts_with("SAMPLE: ")) view_title.erase(0, 8);
#endif
        label(content_, 20, 12, w - 40, view_title.empty() ? "View unavailable" : view_title, 28);
        auto* area = box(content_, 16, 55, w - 32, 263, bg, 0);
        lv_obj_add_flag(area, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(area, LV_DIR_VER);
        generated_.render(area);
        lv_obj_set_scrollbar_mode(area, LV_SCROLLBAR_MODE_ON);
        lv_obj_set_style_width(area, 3, LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_color(area, aurora::rgb(teal), LV_PART_SCROLLBAR);
        lv_obj_update_layout(area);
        if (lv_obj_get_scroll_bottom(area)>0) label(content_, 20, 323, w - 40, "Swipe up for more", 16, muted, true);
    } else {
        title("Connection details", "Advanced status");
        label(content_,20,104,w-40,status_linked_?"Owner status: linked":"Owner status: not linked",20,teal);
        label(content_,20,153,w-40,ptt_live_?"Voice: supervised test":"Voice: not paired",16,muted);
        label(content_,20,194,w-40,status_linked_?"Read-only dashboard. No external actions.":"Local examples only. No external actions.",16,muted);
        label(content_,20,271,w-40,"Theme is local to this device.",16,teal);
    }
}
}  // namespace wisp::shell
