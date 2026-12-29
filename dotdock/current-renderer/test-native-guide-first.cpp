#include "wisp/shell/dotdock_home.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/touch_drag_guard.hpp"
#include "wisp/shell/dotdock_pair_code.hpp"
#include <cstring>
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
static wisp::ui::TouchDragGuard guard;
static void input(lv_indev_t* i,lv_indev_data_t* d){if(pressed){d->point.x=tx;d->point.y=ty;d->state=LV_INDEV_STATE_PRESSED;}else d->state=LV_INDEV_STATE_RELEASED;guard.sample(i,*d,true);}
static lv_obj_t* find(lv_obj_t* o,std::string_view s){if(lv_obj_check_type(o,&lv_label_class)&&std::string_view(lv_label_get_text(o))==s)return o;for(uint32_t i=0;i<lv_obj_get_child_count(o);++i)if(auto* r=find(lv_obj_get_child(o,i),s))return r;return nullptr;}
static lv_obj_t* find_type(lv_obj_t* o,const lv_obj_class_t* cls){if(lv_obj_check_type(o,cls))return o;for(uint32_t i=0;i<lv_obj_get_child_count(o);++i)if(auto* r=find_type(lv_obj_get_child(o,i),cls))return r;return nullptr;}
int main(){
 lv_init();lv_tick_set_cb(tick);auto* d=lv_display_create(320,480);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);lv_display_set_buffers(d,pixels,nullptr,sizeof pixels,LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);lv_display_set_default(d);lv_sysmon_hide_performance(d);lv_display_set_theme(d,wisp::ui::detail::install_theme(d,wisp::ui::default_font()));
 auto* screen=lv_display_get_screen_active(d);lv_theme_apply(screen);auto* touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);lv_indev_set_display(touch,d);lv_indev_set_read_cb(touch,input);guard.install(touch);lv_indev_set_scroll_limit(touch,wisp::ui::TouchDragGuard::slop_px);
 H home;home.start(screen,{wisp::hal::ScreenShapeKind::Rect,320,480,0});
 bool wifi=false;unsigned opened=0,begun=0,gen=0,confirmed=0;std::string requested;auto pair=[&](H::PairAction a,unsigned g){if(a==H::PairAction::Begin){++begun;gen=g;}else if(a==H::PairAction::CompareConfirmed)++confirmed;};
 home.set_wifi_setup([&]{++opened;},[&]{return wifi;});home.set_durable_pairing(pair,"");home.set_durable_site_selector([&](std::string site){requested=std::move(site);return true;});
 H* active=&home;auto step=[&](int x,int y,bool down){tx=x;ty=y;pressed=down;clockms+=30;lv_indev_read(touch);active->refresh();lv_timer_handler();lv_obj_update_layout(screen);lv_refr_now(d);};
 auto tap=[&](int x,int y){step(x,y,true);step(x,y,false);};
 auto click=[&](std::string_view text){lv_obj_update_layout(screen);lv_refr_now(d);auto* o=find(screen,text);if(!o){std::cerr<<"Missing "<<text<<"\n";std::abort();}lv_obj_scroll_to_view_recursive(o,LV_ANIM_OFF);lv_obj_update_layout(screen);lv_refr_now(d);lv_area_t a{};lv_obj_get_coords(o,&a);tap((a.x1+a.x2)/2,(a.y1+a.y2)/2);};
 auto qr_is=[&](std::string_view data,int size){
   auto* visible=find_type(screen,&lv_qrcode_class);assert(visible);
   auto* expected=lv_qrcode_create(lv_layer_top());lv_qrcode_set_size(expected,size);lv_qrcode_set_dark_color(expected,lv_color_black());lv_qrcode_set_light_color(expected,lv_color_white());lv_qrcode_set_quiet_zone(expected,true);
   assert(lv_qrcode_update(expected,data.data(),data.size())==LV_RESULT_OK);
   const auto* a=lv_canvas_get_draw_buf(visible);const auto* b=lv_canvas_get_draw_buf(expected);
   assert(a&&b&&a->header.w==b->header.w&&a->header.h==b->header.h&&a->data_size==b->data_size&&std::memcmp(a->data,b->data,a->data_size)==0);
   lv_obj_delete(expected);
 };
 const auto guide=DOTDOCK_SETUP_GUIDE_URL;
 auto guide_first=[&](){assert(find(screen,"Set up with your Dot")&&find(screen,"Scan this public setup guide.")&&find(screen,"Give the guide to your own Dot. Ask it to set up DotDock.")&&begun==0);qr_is(guide,172);};
 home.refresh();assert(find(screen,"Set up Wi-Fi"));click("Set up Wi-Fi");assert(opened==1&&begun==0);
 wifi=true;clockms+=1000;home.refresh();assert(find(screen,"Choose account Site"));click("Choose account Site");guide_first();assert(!find(screen,"Use saved Site"));
 click("Enter Site");assert(find(screen,"New account Site")&&!find_type(screen,&lv_qrcode_class));auto* area=find_type(screen,&lv_textarea_class);assert(area);
 lv_textarea_set_text(area,"https://fixture-owner.chatgpt.site");lv_obj_send_event(area,LV_EVENT_VALUE_CHANGED,nullptr);click("Review");assert(find(screen,"Confirm new Site")&&begun==0&&requested.empty());click("Use this Site");assert(requested=="https://fixture-owner.chatgpt.site"&&begun==0);
 home.set_durable_site_save_result(true);assert(find(screen,"Saved. Restarting DotDock…"));lv_obj_clean(screen);
 H rebooted;active=&rebooted;rebooted.start(screen,{wisp::hal::ScreenShapeKind::Rect,320,480,0});rebooted.set_wifi_setup([&]{++opened;},[&]{return wifi;});rebooted.set_durable_pairing(pair,requested);rebooted.set_durable_site_selector([&](std::string site){requested=std::move(site);return true;});rebooted.refresh();
 // Persisted former-owner address: both Home and Connection Details link show the guide first; no implicit enrollment.
 click("Link your Dot");guide_first();assert(find(screen,"Enter new Site")&&find(screen,"Use saved Site"));
 click("Use saved Site");assert(find(screen,"Is this your Dot's Site?")&&find(screen,requested)&&begun==0&&!find_type(screen,&lv_qrcode_class));lv_obj_update_layout(screen);{auto* exact=find(screen,requested);lv_area_t a{},f{};lv_obj_get_coords(exact,&a);lv_obj_get_coords(lv_obj_get_parent(exact),&f);assert(a.y1>=f.y1&&a.y2<=f.y2);}
 click("Change Site");guide_first();click("Enter new Site");assert(find(screen,"New account Site")&&begun==0);click("Cancel");
 assert(find(screen,"Connection details"));click("Link your Dot");guide_first();click("Use saved Site");assert(find(screen,requested)&&begun==0);
 // An exact, deliberate own-Site confirmation is the first step that generates an enrollment offer.
 click("Pair my Site");assert(begun==1&&!find_type(screen,&lv_qrcode_class));
 const auto offer=std::string("{\"version\":1,\"pairId\":\"")+std::string(32,'a')+"\",\"devicePublicKey\":\"04"+std::string(128,'b')+"\",\"expires\":1798553000000}";
 assert(rebooted.pairing_qa_update(gen,H::PairUi::Offer,offer));assert(find(screen,"One-time secure device link")&&!find(screen,"Scan this public setup guide."));
 qr_is(wisp::shell::pairing_qa_qr(requested,std::string(32,'a'),"04"+std::string(128,'b'),1798553000000ULL),188);
 assert(rebooted.pairing_qa_update(gen,H::PairUi::Compare,"123456"));assert(find(screen,"Compare both codes")&&confirmed==0);click("Codes match");assert(confirmed==1);assert(rebooted.pairing_qa_update(gen,H::PairUi::Active,""));
 rebooted.set_durable_device_link(true);click("Done");assert(!find(screen,"Link your Dot")&&!find_type(screen,&lv_qrcode_class)&&begun==1);
 click("Setup");click("Connection details");assert(find(screen,"Unlink account")&&!find(screen,"Link your Dot")&&!find(screen,"Change account Site"));
 // Simulate already-confirmed unlink, never call actual backend; verify new setup path remains available with saved former origin.
 rebooted.set_durable_unlink_state(H::UnlinkUi::Pending);rebooted.set_durable_unlink_state(H::UnlinkUi::None);assert(find(screen,"Connection details")&&find(screen,"Change account Site"));click("Link your Dot");assert(find(screen,"Set up with your Dot")&&begun==1);qr_is(guide,172);
 // Max valid address is never clipped behind the warning: scroll full stored text within fixed panel.
 const std::string longest="https://"+std::string(63,'w')+"."+std::string(63,'w')+"."+std::string(11,'w')+".chatgpt.site";
 assert(longest.size()==160&&wisp::shell::pairing_qa_origin(longest));
 rebooted.set_durable_pairing(pair,longest);click("Use saved Site");lv_obj_update_layout(screen);
 auto* exact=find(screen,longest);assert(exact);auto* panel=lv_obj_get_parent(exact);
 assert(lv_obj_has_flag(panel,LV_OBJ_FLAG_SCROLLABLE)&&lv_obj_get_scroll_bottom(panel)>0);
 lv_area_t frame{},message{},button{},end{};
 lv_obj_get_coords(panel,&frame);lv_obj_get_coords(find(screen,"Only continue if your own Dot gave you this exact Site. If this dock belonged to someone else, set up a new Site instead."),&message);lv_obj_get_coords(find(screen,"Pair my Site"),&button);
 assert(frame.y2<message.y1&&message.y2<button.y1);
 step(160,frame.y2-8,true);for(int y=frame.y2-12;y>=frame.y1+12;y-=6)step(160,y,true);
 assert(lv_obj_get_scroll_y(panel)>0);step(240,(button.y1+button.y2)/2,true);step(240,(button.y1+button.y2)/2,false);assert(begun==1&&find(screen,longest));
 lv_obj_scroll_to_y(panel,9999,LV_ANIM_OFF);lv_obj_update_layout(screen);lv_obj_get_coords(exact,&end);assert(end.y2<=frame.y2&&begun==1);
 // Fresh long Site entry uses identical safe exact review, never save on a drag.
 click("Change Site");click("Enter new Site");auto* draft=find_type(screen,&lv_textarea_class);assert(draft);
 lv_textarea_set_text(draft,longest.c_str());lv_obj_send_event(draft,LV_EVENT_VALUE_CHANGED,nullptr);click("Review");assert(find(screen,"Confirm new Site"));
 auto* fresh_exact=find(screen,longest);assert(fresh_exact);auto* fresh_panel=lv_obj_get_parent(fresh_exact);lv_obj_update_layout(screen);
 assert(lv_obj_get_scroll_bottom(fresh_panel)>0);lv_obj_get_coords(fresh_panel,&frame);lv_obj_get_coords(find(screen,"Use only the exact Site your own Dot gave you. Restart keeps Wi-Fi and display settings."),&message);lv_obj_get_coords(find(screen,"Use this Site"),&button);
 assert(frame.y2<message.y1&&message.y2<button.y1);
 const auto original=requested;
 step(160,frame.y2-8,true);for(int y=frame.y2-12;y>=frame.y1+12;y-=6)step(160,y,true);
 assert(lv_obj_get_scroll_y(fresh_panel)>0);step(240,(button.y1+button.y2)/2,true);step(240,(button.y1+button.y2)/2,false);assert(requested==original&&begun==1);
 lv_obj_scroll_to_y(fresh_panel,9999,LV_ANIM_OFF);lv_obj_update_layout(screen);lv_obj_get_coords(fresh_exact,&end);assert(end.y2<=frame.y2);
 click("Use this Site");assert(requested==longest&&begun==1);
 std::cout<<"PASS actual 320x480 physical pointer first-run, exact public guide QR, saved former-owner guide Home/Setup, explicit address review, exact distinct pairing QR and compare, already linked, unlink/relink\n";
}
