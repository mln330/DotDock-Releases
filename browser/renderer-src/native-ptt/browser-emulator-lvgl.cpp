#include "wisp/shell/dotdock_home.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#include "theme_internal.hpp"
#include <emscripten.h>
#include <cstdint>
#include <memory>
#include <array>
static uint64_t virtual_ms=0;
namespace wisp::os { uint64_t now_ms(){return virtual_ms;} }
namespace wisp::ui { const lv_font_t* default_font(){return &lv_font_montserrat_16;} }
static std::unique_ptr<wisp::shell::DotDockHome> home;
static lv_display_t* display;
static lv_indev_t* touch;
static lv_obj_t* active;
static int tx=0,ty=0; static bool down=false;
alignas(16) static uint16_t pixel[320*480];
static unsigned char rgba[320*480*4];
EM_JS(void, browser_frame,(const unsigned char* ptr),{
 const ctx=Module.canvas.getContext("2d");
 const copy=new Uint8ClampedArray(HEAPU8.subarray(ptr,ptr+320*480*4));
 ctx.putImageData(new ImageData(copy,320,480),0,0);
});
static void flush(lv_display_t* d,const lv_area_t* a,uint8_t* data){
 const uint16_t* src=reinterpret_cast<const uint16_t*>(data);
 for(int y=a->y1;y<=a->y2;++y)for(int x=a->x1;x<=a->x2;++x){
  auto c=*src++;size_t i=(y*320+x)*4;
  rgba[i]=((c>>11)&31)*255/31;rgba[i+1]=((c>>5)&63)*255/63;rgba[i+2]=(c&31)*255/31;rgba[i+3]=255;
 }
 lv_display_flush_ready(d);browser_frame(rgba);
}
static uint32_t tick(){return uint32_t(virtual_ms);}
static void input(lv_indev_t*,lv_indev_data_t* data){data->point.x=tx;data->point.y=ty;data->state=down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
extern "C" {
EMSCRIPTEN_KEEPALIVE void dd_render_init(){
 lv_init(); lv_tick_set_cb(tick);
 display=lv_display_create(320,480);lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);
 lv_display_set_buffers(display,pixel,nullptr,sizeof(pixel),LV_DISPLAY_RENDER_MODE_FULL);
 lv_display_set_flush_cb(display,flush);
 lv_display_set_default(display);lv_sysmon_hide_performance(display);
 lv_display_set_theme(display,wisp::ui::detail::install_theme(display,wisp::ui::default_font()));
 active=lv_display_get_screen_active(display);lv_theme_apply(active);
 touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);lv_indev_set_display(touch,display);lv_indev_set_read_cb(touch,input);
 home=std::make_unique<wisp::shell::DotDockHome>();home->start(active,{wisp::hal::ScreenShapeKind::Rect,320,480,0});
 lv_refr_now(display);
}
EMSCRIPTEN_KEEPALIVE void dd_render_tick(int ms){if(ms>0)virtual_ms+=ms;home->refresh();lv_timer_handler();lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE int dd_render_view(const char* spec){return bool(home->show_view(spec));}
EMSCRIPTEN_KEEPALIVE void dd_render_identity(const char* name){home->set_identity(name);}
EMSCRIPTEN_KEEPALIVE void dd_render_theme(int light){home->set_light_theme(light!=0);lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE int dd_render_get_theme(){return home->light_theme();}
EMSCRIPTEN_KEEPALIVE void dd_render_usage_demo(int mode){home->set_usage_demo(mode);lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE void dd_render_brief_hour(int h){if(h>=0&&h<=23)home->set_brief_hour(static_cast<unsigned>(h));}
EMSCRIPTEN_KEEPALIVE void dd_render_clock(const char* time,const char* date){home->set_clock_text(time?time:"",date?date:"");lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE void dd_render_status_link(int active){home->set_status_link(active!=0);lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE void dd_render_status_clear(){home->clear_status_snapshot();lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE int dd_render_status_snapshot(const char* json,int ttl_ms,int age){if(ttl_ms<=0||age<0)return 0;const auto ok=home->apply_status_snapshot(json?json:"",static_cast<unsigned>(ttl_ms),static_cast<unsigned>(age));lv_refr_now(display);return ok;}
EMSCRIPTEN_KEEPALIVE void dd_render_attention_demo(int mode){home->set_attention_demo(mode);lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE void dd_render_ptt_enable(int value){home->enable_ptt_demo(value!=0);lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE void dd_render_ptt_mode(int mode){home->enable_ptt_mode(mode);lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE int dd_render_ptt_view(int generation,const char* spec,int ttl_ms){const auto ok=home->ptt_view(generation,spec?spec:"",ttl_ms);lv_refr_now(display);return ok;}
EMSCRIPTEN_KEEPALIVE void dd_render_ptt_clear_view(){home->clear_ptt_view();lv_refr_now(display);}
EMSCRIPTEN_KEEPALIVE int dd_render_ptt_event(){return home->take_ptt_event();}
EMSCRIPTEN_KEEPALIVE int dd_render_ptt_generation(){return home->ptt_generation();}
EMSCRIPTEN_KEEPALIVE int dd_render_ptt_update(int generation,int update,const char* value){const auto ok=home->ptt_update(generation,update,value?value:"");lv_refr_now(display);return ok;}
EMSCRIPTEN_KEEPALIVE void dd_render_touch(int x,int y,int pressed){tx=x;ty=y;down=pressed!=0;lv_indev_read(touch);home->refresh();lv_refr_now(display);}
}
