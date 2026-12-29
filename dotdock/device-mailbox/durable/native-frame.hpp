#pragma once
#include "durable-device.hpp"
#include <functional>
#include <vector>
#include <string>
namespace ddprod {
constexpr unsigned FrameWidth=320,FrameHeight=480,FrameRows=12,FrameBands=40,FrameBandBytes=FrameWidth*FrameRows*2,FrameMax=65536;
// The native LVGL full-invalidation path must flush exactly forty full-width
// bands. Fail closed on missing/duplicate/partial bands, do not invent pixels.
class NativeFrameCapture {
 std::function<bool(std::span<const uint8_t>)> append_;unsigned next_=0;size_t total_=0;bool valid_=false;
 bool emit(std::span<const uint8_t> b){if(!valid_||b.size()>FrameMax-total_||!append_||!append_(b)){valid_=false;return false;}total_+=b.size();return true;}
 public:
 bool begin(std::function<bool(std::span<const uint8_t>)> encryptedAppend){append_=std::move(encryptedAppend);next_=0;total_=0;valid_=bool(append_);const std::array<uint8_t,4> magic{'D','D','F',1};return emit(magic);}
 bool band(int x,int y,int w,int h,std::span<const uint8_t> pixel){
  if(!valid_||next_>=FrameBands||x!=0||y!=int(next_*FrameRows)||w!=FrameWidth||h!=FrameRows||pixel.size()!=FrameBandBytes){valid_=false;return false;}
  // RLE runs of exactly one little-endian RGB565 pixel, max 255; fall back
  // to raw for noisy bands. Only per-band plaintext scratch exists.
  std::vector<uint8_t> rle;rle.reserve(FrameBandBytes);for(size_t i=0;i<pixel.size();){size_t count=1;while(count<255&&i+count*2<pixel.size()&&pixel[i+count*2]==pixel[i]&&pixel[i+count*2+1]==pixel[i+1])++count;
   if(rle.size()+3>=pixel.size()){wipe(rle);rle.clear();break;}rle.push_back(count);rle.push_back(pixel[i]);rle.push_back(pixel[i+1]);i+=count*2;}
  const bool compressed=!rle.empty();const auto payload=compressed?std::span<const uint8_t>(rle):pixel;const std::array<uint8_t,4> head{uint8_t(next_),uint8_t(compressed),uint8_t(payload.size()),uint8_t(payload.size()>>8)};
  const bool ok=emit(head)&&emit(payload);wipe(rle);if(ok)++next_;return ok;
 }
 bool complete()const{return valid_&&next_==FrameBands;}
 size_t size()const{return total_;}
};
inline std::string frameAad(std::string_view origin,std::string_view owner,std::string_view box,std::string_view frame,uint64_t seq,uint64_t issued,uint64_t expires){return "dotdock/native-frame/aad/v1\n"+std::string(origin)+"\n"+std::string(owner)+"\n"+std::string(box)+"\n"+std::string(frame)+"\n"+std::to_string(seq)+"\n"+std::to_string(issued)+"\n"+std::to_string(expires);}
inline std::string frameKeyText(std::string_view origin,std::string_view owner,std::string_view box,std::string_view frame){return "dotdock/native-frame/key/v1\n"+std::string(origin)+"\n"+std::string(owner)+"\n"+std::string(box)+"\n"+std::string(frame);}
inline std::string frameProofText(std::string_view aad,std::string_view digest,uint64_t ts,std::string_view nonce){return "dotdock/native-frame/upload/v1\n"+std::string(aad)+"\n"+std::string(digest)+"\n"+std::to_string(ts)+"\n"+std::string(nonce);}
}
