from pathlib import Path
from math import floor,ceil
from PIL import Image,ImageDraw,ImageFont
import argparse
parser=argparse.ArgumentParser()
parser.add_argument('--font-dir',type=Path,default=Path('/usr/share/fonts/truetype/artifacts/jost'))
parser.add_argument('--output',type=Path,default=Path('jost-fonts.inc'))
args=parser.parse_args()
font_dir=args.font_dir
# Compact punctuation & accents that fit original fixed line metrics (no ASCII layout changes).
# Explicit selected code points avoid unsupported glyph masquerading as a valid cmap entry.
EXTRAS=sorted(set(map(ord,'¡¢£¥§©®°±²³·¹¿Æ×Øßàáâäåæèéêëìíîïñòóôö÷øùúûüýÿ–—‘’“”•…€−≤≥')))

lines=['// Generated from Jost (SIL Open Font License); ASCII plus common Latin punctuation/accents; fallback for other glyphs.', '#include "wisp/shell/dotdock_palette.hpp"', 'namespace wisp::shell::aurora {']
for size,weight in [(16,'400Regular'),(18,'400Regular'),(20,'700Bold'),(22,'700Bold'),(24,'700Bold'),(32,'700Bold')]:
 z=4; px=17 if size==16 else size; stroke=1 if size<=18 else 0
 f=ImageFont.truetype(str(font_dir/f'Jost_{weight}.ttf'),px*z)
 a=d=0; glyphs=[]; data=[]; n=f'f{size}'
 for cp in [*range(32,127),*EXTRAS]:
  ch=chr(cp); L,T,R,B=f.getbbox(ch,anchor='ls',stroke_width=stroke); l,t,r,b=floor(L/z),floor(T/z),ceil(R/z),ceil(B/z); w,h=r-l,b-t; adv=round(f.getlength(ch)*16/z);a=max(a,-t);d=max(d,b)
  if w and h:
   im=Image.new('L',(w*z,h*z)); ImageDraw.Draw(im).text((-l*z,-t*z),ch,font=f,fill=255,anchor='ls',stroke_width=stroke,stroke_fill=255);im=im.resize((w,h),Image.Resampling.LANCZOS)
   p=[round(i/17) for i in im.getdata()]
   if len(p)%2:p.append(0)
   packed=[(p[i]<<4)|p[i+1] for i in range(0,len(p),2)]
  else:packed=[]
  glyphs.append(f'{{{len(data)},{adv},{w},{h},{l},{-b}}}')
  data.extend(packed)
 lines += [f'static const uint8_t {n}_bitmap[] = {{'+','.join(map(str,data))+'};',
 f'static const lv_font_fmt_txt_glyph_dsc_t {n}_glyphs[] = {{{{0,0,0,0,0,0}},'+','.join(glyphs)+'};',
 f'static const uint16_t {n}_extra_codes[] = {{'+','.join(str(cp-EXTRAS[0]) for cp in EXTRAS)+'};',
 f'static const lv_font_fmt_txt_cmap_t {n}_cmap[] = {{{{32,95,1,nullptr,nullptr,0,LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}},{{{EXTRAS[0]},{EXTRAS[-1]-EXTRAS[0]+1},96,{n}_extra_codes,nullptr,{len(EXTRAS)},LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}}}};', 
 f'static const lv_font_fmt_txt_dsc_t {n}_dsc={{.glyph_bitmap={n}_bitmap,.glyph_dsc={n}_glyphs,.cmaps={n}_cmap,.kern_dsc=nullptr,.kern_scale=0,.cmap_num=2,.bpp=4,.kern_classes=0,.bitmap_format=0,.stride=0}};',
 f'const lv_font_t jost{size}={{.get_glyph_dsc=lv_font_get_glyph_dsc_fmt_txt,.get_glyph_bitmap=lv_font_get_bitmap_fmt_txt,.release_glyph=nullptr,.line_height={max(a+d+2,px+2)},.base_line={d+1},.subpx=0,.kerning=0,.static_bitmap=0,.underline_position=0,.underline_thickness=0,.dsc=&{n}_dsc,.fallback=&lv_font_montserrat_{16 if size<=22 else size},.user_data=nullptr}};']
 print(size,len(data),'glyph bytes',a,d)
lines+=['}']
args.output.write_text('\n'.join(lines))
