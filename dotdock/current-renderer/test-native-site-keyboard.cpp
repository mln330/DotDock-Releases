#include "wisp/shell/dotdock_home.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/touch_drag_guard.hpp"
#include "wisp/shell/dotdock_pair_code.hpp"
#include <cstring>
#include <set>
#include <fstream>
#include "src/widgets/buttonmatrix/lv_buttonmatrix_private.h"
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
 H::DisplayPreferences prefs;home.set_display_preferences([&]{return prefs;},[&](auto,int,std::function<void(bool)> done){done(true);return true;},"fixture");
 auto field=[&](){auto* a=find_type(screen,&lv_textarea_class);assert(a);return a;};
 auto text=[&](){return std::string(lv_textarea_get_text(field()));};
 auto keyboard=[&](){auto* k=find_type(screen,&lv_keyboard_class);assert(k);return k;};
 auto key_area=[&](std::string_view key){
   auto* k=keyboard();lv_obj_update_layout(screen);auto* bm=reinterpret_cast<lv_buttonmatrix_t*>(k);lv_area_t ka{};lv_obj_get_coords(k,&ka);
   for(uint32_t i=0;i<bm->btn_cnt;++i){auto* name=lv_buttonmatrix_get_button_text(k,i);if(name&&key==name){lv_area_t a=bm->button_areas[i];a.x1+=ka.x1;a.x2+=ka.x1;a.y1+=ka.y1;a.y2+=ka.y1;return a;}}
   std::cerr<<"Missing site key "<<key<<"\n";std::abort();
 };
 auto key=[&](std::string_view k){auto a=key_area(k);tap((a.x1+a.x2)/2,(a.y1+a.y2)/2);};
 auto type=[&](std::string_view value){for(char c:value)key(std::string_view(&c,1));};
 auto geometry=[&](){
   auto* k=keyboard();auto* ta=field();lv_obj_update_layout(screen);lv_refr_now(d);
   lv_area_t kb{},input{},pane{},review{};lv_obj_get_coords(k,&kb);lv_obj_get_coords(ta,&input);lv_obj_get_coords(lv_obj_get_parent(k),&pane);lv_obj_get_coords(find(screen,"Review"),&review);
   assert(kb.x1>=pane.x1&&kb.x2<=pane.x2&&kb.y1>input.y2&&kb.y2<review.y1&&kb.y2<=pane.y2);
   assert(lv_keyboard_get_mode(k)==LV_KEYBOARD_MODE_USER_1&&lv_keyboard_get_textarea(k)==ta);
   auto* bm=reinterpret_cast<lv_buttonmatrix_t*>(k);assert(bm->btn_cnt==43);int min_w=1000,min_h=1000;
   for(uint32_t i=0;i<bm->btn_cnt;++i){
     auto* label=lv_buttonmatrix_get_button_text(k,i);assert(label&&std::string_view(label)!=LV_SYMBOL_KEYBOARD&&std::string_view(label)!=LV_SYMBOL_OK&&std::string_view(label)!=LV_SYMBOL_CLOSE);
     auto a=key_area(label); assert(a.x1>=kb.x1&&a.x2<=kb.x2&&a.y1>=kb.y1&&a.y2<=kb.y2);
     min_w=std::min(min_w,a.x2-a.x1+1);min_h=std::min(min_h,a.y2-a.y1+1);
     // Rendered key region contains actual nonuniform pixels (glyph with key background).
     std::set<uint16_t> value;for(int y=a.y1;y<=a.y2;++y)for(int x=a.x1;x<=a.x2;++x)value.insert(pixels[y*320+x]);assert(value.size()>1);
   }
   assert(min_w>=25&&min_h>=30);
   std::cout<<"Visible 43 URL keys: minimum "<<min_w<<"x"<<min_h<<"; keyboard bounds "<<kb.x1<<","<<kb.y1<<".."<<kb.x2<<","<<kb.y2<<"\n";
 };
 home.refresh();assert(find(screen,"Set up Wi-Fi"));click("Set up Wi-Fi");assert(opened==1&&begun==0);
 wifi=true;clockms+=1000;home.refresh();click("Choose account Site");click("Enter Site");
 assert(text()=="https://"&&requested.empty()&&begun==0);geometry();
 for(int size:{1,2,0}){prefs.text_size=size;home.set_display_preferences([&]{return prefs;},[&](auto,int,std::function<void(bool)> done){done(true);return true;},"fixture");geometry();assert(text()=="https://");}
 // Actual framebuffer dump (synthetic/native fixture, no personal data).
 if(const char* file=std::getenv("DD_KEYBOARD_PPM")){
   std::ofstream f(file,std::ios::binary);f<<"P6\n320 480\n255\n";for(auto x:pixels){char rgb[3]={char(((x>>11)&31)*255/31),char(((x>>5)&63)*255/63),char((x&31)*255/31)};f.write(rgb,3);}
 }
 // Preserve and edit the exact HTTPS prefix with visible punctuation.
 for(int i=0;i<3;++i)key(LV_SYMBOL_BACKSPACE);assert(text()=="https");type("://");assert(text()=="https://");
 const auto before=text();auto a=key_area("q"),b=key_area("w");step((a.x1+a.x2)/2,(a.y1+a.y2)/2,true);step((b.x1+b.x2)/2,(b.y1+b.y2)/2,true);step((b.x1+b.x2)/2,(b.y1+b.y2)/2,false);assert(text()==before);
 // Jitter is an intentional single tap; drag does not type.
 a=key_area("f");int x=(a.x1+a.x2)/2,y=(a.y1+a.y2)/2;step(x,y,true);step(x+2,y+2,true);step(x,y,false);assert(text()=="https://f");
 type("ixture-owner32.chatgpt.site");assert(text()=="https://fixture-owner32.chatgpt.site");
 const auto normal=text();key("x");key(LV_SYMBOL_BACKSPACE);assert(text()==normal);
 auto pos=lv_textarea_get_cursor_pos(field());key(LV_SYMBOL_LEFT);assert(lv_textarea_get_cursor_pos(field())==pos-1);key(LV_SYMBOL_RIGHT);assert(lv_textarea_get_cursor_pos(field())==pos);
 // Repaint from an unrelated display preference; draft survives.
 home.set_light_theme(true);geometry();assert(text()==normal);home.set_light_theme(false);assert(text()==normal);
 click("Review");assert(find(screen,"Confirm new Site")&&find(screen,normal)&&requested.empty()&&begun==0);
 click("Back");assert(text()==normal&&find_type(screen,&lv_keyboard_class));
 // Re-enter from fresh route and type entire maximum-length allowed address using pointer.
 click("Cancel");click("Link your Dot");click("Enter Site");assert(text()=="https://");
 const auto longest=std::string("https://")+std::string(63,'w')+"."+std::string(63,'w')+"."+std::string(11,'w')+".chatgpt.site";
 assert(longest.size()==160);type(std::string_view(longest).substr(8));assert(text()==longest);
 key("x");assert(text()==longest);click("Review");assert(find(screen,"Confirm new Site")&&find(screen,longest)&&requested.empty()&&begun==0);
 click("Use this Site");assert(requested==longest&&begun==0);
 std::cout<<"PASS actual visible native URL keyboard and real pointer full normal + 160-byte entry, prefix, digits, punctuation, cursor, backspace, jitter, drag, redraw, manual Review and save only\n";
}
