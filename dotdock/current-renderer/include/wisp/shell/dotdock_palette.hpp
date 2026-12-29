#pragma once
#include "lvgl.h"
#include <cstdint>
// Shared UI palette. One boolean selects lightweight color tokens; fonts and layouts are shared.
namespace wisp::shell::aurora {
inline bool light = false; // single UI-thread appliance, no per-view state
inline uint32_t color(uint32_t c) {
 switch(c) {
  case 0x141B1E:return light?0xE3EAF4:0x101C30;
  case 0x202B2E:return light?0xFFFFFF:0x21334E;
  case 0xF1F3EF:return light?0x0D223E:0xF0F5FF;
  case 0xA2B4B3:return light?0x294464:0xAEC4E4;
  case 0x73BDB1:return light?0x164994:0x91BCFF;
  case 0xDD9767:return light?0x843511:0xFFC47F;
  case 0x344447:return light?0xA7B8CC:0x2B4162;
  case 0x202F31:return light?0xD3E3F9:0x192B47;
  case 0x3A3028:return light?0xFBE2CA:0x3C3440;
  case 0x393028:return light?0xCFDFF7:0x283B5D;
  case 0x314441:return light?0xC6DAF9:0x304B76;
  case 0x182526:return light?0xC5DBF9:0x233F67;
  case 0x355150:return light?0x81A8E6:0x4B79B9;
  case 0x111D20:return 0x112440;
  case 0x2B4342:return light?0x89B2EE:0x3B659D;
  case 0x88B9B0:return light?0x164994:0x91BCFF;
  case 0x122528:return light?0xFFFFFF:0x101C30;
  case 0x334447:return light?0xA7B8CC:0x2B4162;
  case 0xCED9D8:return light?0x3B5A7D:0xD3E3F8;
  case 0x8DBFCB:return light?0x285899:0x83B9F0;
  case 0xE9B470:return light?0x99510F:0xFFCA7C;
  case 0x4A515A:return light?0xC9D6E6:0x21334E;
  default:return c;
 }
}
inline uint32_t outline(uint32_t c){return c==0x3A3028?0xA66236:0x647995;}
inline lv_color_t rgb(uint32_t c){return lv_color_hex(color(c));}
extern const lv_font_t jost16,jost18,jost20,jost22,jost24,jost32;
inline const lv_font_t* font(int sz){return sz>=48?&lv_font_montserrat_48:sz>=32?&jost32:sz>=24?&jost24:sz>=20?&jost20:&jost16;}
}
