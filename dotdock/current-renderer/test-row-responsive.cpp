#include "wisp/shell/dotdock_scene.hpp"
#include "wisp/shell/dotdock_palette.hpp"
#include "wisp/ui/fonts.hpp"
#include "theme_internal.hpp"
#include "jost-fonts.inc"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
namespace wisp::ui { const lv_font_t* default_font(){return &lv_font_montserrat_16;} }
static uint16_t pixel[320*480];
static unsigned char rgb[320*480*3];
static uint32_t ms=0;
static void flush(lv_display_t* d,const lv_area_t* a,uint8_t* data) {
 const uint16_t* src=reinterpret_cast<const uint16_t*>(data);
 for(int y=a->y1;y<=a->y2;++y)for(int x=a->x1;x<=a->x2;++x){auto c=*src++;auto i=(y*320+x)*3;rgb[i]=((c>>11)&31)*255/31;rgb[i+1]=((c>>5)&63)*255/63;rgb[i+2]=(c&31)*255/31;}
 lv_display_flush_ready(d);
}
static uint32_t tick(){return ms;}
static std::vector<lv_obj_t*> labels,rows;
void inspect(lv_obj_t* obj){
 if(lv_obj_check_type(obj,&lv_label_class))labels.push_back(obj);
 if(lv_obj_get_style_border_side(obj,LV_PART_MAIN)==LV_BORDER_SIDE_BOTTOM&&lv_obj_get_style_border_width(obj,LV_PART_MAIN)==1)rows.push_back(obj);
 for(uint32_t i=0;i<lv_obj_get_child_count(obj);++i)inspect(lv_obj_get_child(obj,i));
}
void check(const std::vector<std::string>& expected){
 for(auto& s:expected){
  auto it=std::find_if(labels.begin(),labels.end(),[&](lv_obj_t* l){return s==lv_label_get_text(l);});
  assert(it!=labels.end());auto* l=*it;
  assert(lv_label_get_long_mode(l)==LV_LABEL_LONG_WRAP);
  lv_point_t measured{};lv_text_get_size(&measured,s.c_str(),lv_obj_get_style_text_font(l,LV_PART_MAIN),lv_obj_get_style_text_letter_space(l,LV_PART_MAIN),lv_obj_get_style_text_line_space(l,LV_PART_MAIN),lv_obj_get_content_width(l),LV_TEXT_FLAG_NONE);
  lv_area_t bounds{},parent{};lv_obj_get_coords(l,&bounds);lv_obj_get_content_coords(lv_obj_get_parent(l),&parent);
  std::cerr<<s<<" width "<<lv_obj_get_content_width(l)<<" content h "<<lv_obj_get_content_height(l)<<" measure "<<measured.x<<","<<measured.y<<" bounds "<<bounds.x1<<","<<bounds.x2<<" parent "<<parent.x1<<","<<parent.x2<<"\n";
  assert(measured.y<=lv_obj_get_content_height(l));
  assert(bounds.x1>=parent.x1&&bounds.x2<=parent.x2);
 }
}
int main(int argc,char**argv){
 assert(argc==4||argc==5);const bool grid=argc==5;const int width=std::stoi(argv[1]);bool light=std::stoi(argv[2]);wisp::shell::aurora::light=light;
 lv_init();lv_tick_set_cb(tick);auto* d=lv_display_create(320,480);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);
 lv_display_set_buffers(d,pixel,nullptr,sizeof(pixel),LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);lv_display_set_default(d);lv_sysmon_hide_performance(d);
 lv_display_set_theme(d,wisp::ui::detail::install_theme(d,wisp::ui::default_font()));
 auto* screen=lv_display_get_screen_active(d);lv_theme_apply(screen);lv_obj_set_style_bg_color(screen,wisp::shell::aurora::rgb(0x141B1E),0);
 auto* area=lv_obj_create(screen);lv_obj_remove_style_all(area);lv_obj_set_pos(area,16,40);lv_obj_set_size(area,width,420);lv_obj_set_scroll_dir(area,LV_DIR_VER);
 const std::string row1=R"({"type":"row","icon":"clock","label":"Earth","primary":"12,742 km","secondary":"Rocky"})";
 const std::string row2=R"({"type":"row","icon":"check","label":"Mars","primary":"6,779 km","secondary":"Rocky"})";
 const std::string row3=R"({"type":"row","icon":"rain","label":"Tue 22","primary":"38/34","secondary":"Rain"})";
 const std::string row4=R"({"type":"row","icon":"power","label":"Very long equipment identifier","primary":"123,456,789,012,345 km","secondary":"Long secondary detail"})";
 std::string nodes=R"({"type":"rows","children":[)"+row1+","+row2+","+row3+","+row4+"]}";
 if(grid)nodes=R"({"type":"grid","columns":2,"children":[)"+nodes+R"(,{"type":"card","title":"Other column","children":[{"type":"text","text":"No overlap"}]}]})";
 const std::string spec=R"({"version":2,"view_id":"fixture","title":"Responsive rows","nodes":[)"+nodes+"]}";
 wisp::shell::dotdock::SceneView view;auto loaded=view.load(spec);assert(bool(loaded));view.render(area);
 lv_obj_update_layout(area);ms+=100;lv_timer_handler();lv_refr_now(d);inspect(area);
 check({"Earth","12,742 km","Mars","6,779 km","Tue 22","38/34","Rain","Very long equipment identifier","123,456,789,012,345 km","Long secondary detail"});
 assert(rows.size()==4);
 for(auto* r:rows)std::cerr<<"row width "<<lv_obj_get_width(r)<<" row height "<<lv_obj_get_height(r)<<"\n";
 if(width>=288&&!grid){assert(lv_obj_get_height(rows[0])==29);assert(lv_obj_get_height(rows[1])==29);assert(lv_obj_get_height(rows[2])==29);assert(lv_obj_get_height(rows[3])>29);}
 else assert(std::all_of(rows.begin(),rows.end(),[](auto* r){return lv_obj_get_height(r)>29;}));
 std::ofstream out(argv[3],std::ios::binary);out<<"P6\n320 480\n255\n";out.write((char*)rgb,sizeof(rgb));
 std::cout<<"PASS actual LVGL "<<width<<" "<<light<<"\n";
}
