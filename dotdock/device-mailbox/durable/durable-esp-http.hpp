#pragma once
#include "durable-native-client.hpp"
#include "native-audio-wire.hpp"
#include "request-budget.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include <strings.h>
#include <cstring>
#include <vector>
namespace ddprod {
struct NativeAudioHttpReply{int status=0;std::vector<uint8_t> bytes;};
struct EspResponseBuffer {
 size_t cap=0;int64_t start=0;std::string data,type;std::vector<uint8_t> media;
 bool bad=false,hasType=false,hasEncoding=false,audio=false,idle=false,stopped=false;
 const std::function<bool()>* cancelled=nullptr;
};
inline esp_err_t durableHttpEvent(esp_http_client_event_t* e){
 if(!e||!e->user_data)return ESP_FAIL;
 auto& b=*static_cast<EspResponseBuffer*>(e->user_data);
 const auto delta=esp_timer_get_time()-b.start;
 const bool cancelled=b.idle&&b.cancelled&&*b.cancelled&&(*b.cancelled)();
 if(b.bad||!requestBudgetAllows(delta,b.idle,cancelled)){
  b.bad=true;
  // esp_http_client ignores some event return values. Shutdown only this
  // optional connected socket from its own network task, never destroy the
  // client in a parser callback or touch the shared ordinary/voice socket.
  if(b.idle&&!b.stopped&&e->client){
   b.stopped=true;const int fd=esp_http_client_get_socket(e->client);
   if(fd>=0)(void)::shutdown(fd,SHUT_RDWR);
  }
  return ESP_FAIL;
 }
 if(e->event_id==HTTP_EVENT_ON_HEADER&&e->header_key){
  if(strcasecmp(e->header_key,"Content-Type")==0){
   if(b.hasType||!e->header_value||
      (strcmp(e->header_value,"application/json")!=0&&(!b.audio||strcmp(e->header_value,"application/octet-stream")!=0))){b.bad=true;return ESP_FAIL;}
   b.hasType=true;b.type=e->header_value;
   // A playback denial is a small JSON response, never a large audio body.
   if(b.audio&&b.type=="application/json")b.cap=std::min(b.cap,size_t(1024));
  }
  if(strcasecmp(e->header_key,"Content-Encoding")==0){
   if(b.hasEncoding||!e->header_value||strcasecmp(e->header_value,"identity")!=0){b.bad=true;return ESP_FAIL;}
   b.hasEncoding=true;
  }
 }
 if(e->event_id==HTTP_EVENT_ON_DATA){
  const auto size=b.audio?b.media.size():b.data.size();
  if(e->data_len<0||(!e->data&&e->data_len!=0)||!b.hasType||size>b.cap||size_t(e->data_len)>b.cap-size){b.bad=true;return ESP_FAIL;}
  if(e->data_len){
   if(b.audio){auto p=static_cast<const uint8_t*>(e->data);b.media.insert(b.media.end(),p,p+e->data_len);}
   else b.data.append(static_cast<const char*>(e->data),size_t(e->data_len));
  }
 }
 return ESP_OK;
}
inline bool devicePath(std::string_view p){
 return p=="/durable/device/unlink"||p=="/durable/device/gesture/poll"||p=="/durable/device/mirror/poll"||p=="/durable/device/read"||p=="/durable/device/dashboard/read"||p=="/durable/device/idle/read"||p=="/durable/device/voice/request"||p=="/durable/device/voice/request-intent"||p=="/durable/device/voice/request-intent-v2"||p=="/durable/device/voice/audio-cancel"||p=="/durable/device/voice/reply"||p=="/durable/device/voice/ack"||
 p=="/durable/device/pair/response"||p=="/durable/device/pair/confirm"||p=="/durable/device/pair/state";
}
// Serial native network worker, one TLS connection for JSON and encrypted audio
// on the same approved HTTPS origin. Every operation retains its independent
// nonce/proof. No retries, redirects, cross-origin reuse or retained body ptr.
class EspHttpsSession {
 esp_http_client_handle_t client_=nullptr;
 std::string origin_;
 EspResponseBuffer buffer_;
 std::function<bool()> idleCancelled_;
 enum class Mode {Json,Frame,Offer,Upload,Playback};
 public:
 EspHttpsSession()=default;
 EspHttpsSession(const EspHttpsSession&)=delete;
 EspHttpsSession& operator=(const EspHttpsSession&)=delete;
 ~EspHttpsSession(){reset();}
 void reset(){
  if(client_){esp_http_client_cleanup(client_);client_=nullptr;}
  origin_.clear();clearBuffer();
 }
 private:
 void clearBuffer(){
  // Never keep even encrypted audio on the session after an operation.
  for(volatile uint8_t& x:buffer_.media)x=0;
  buffer_={};
 }
 static bool okClear(esp_err_t err){return err==ESP_OK||err==ESP_ERR_NOT_FOUND;}
 bool clearRequest(){
  const auto body=esp_http_client_set_post_field(client_,nullptr,0);
  const auto frame=esp_http_client_delete_header(client_,"X-DD-Frame");
  const auto audio=esp_http_client_delete_header(client_,"X-DD-Native-Audio");
  return okClear(body)&&okClear(frame)&&okClear(audio);
 }
 int perform(std::string_view approvedOrigin,std::string_view route,std::string_view payload,std::string_view meta,size_t cap,bool clockSynced,Mode mode){
  const bool frame=mode==Mode::Frame,upload=mode==Mode::Upload,play=mode==Mode::Playback;
  const bool idle=route=="/durable/device/idle/read";
  const bool audio=mode==Mode::Offer||upload||play;
  const auto json=[&](size_t n){return !payload.empty()&&payload.size()<=n&&payload.find('\0')==payload.npos&&meta.empty();};
  const bool valid=frame?(route=="/durable/device/frame/upload"&&meta.size()<=512&&!meta.empty()&&payload.size()>=180&&payload.size()<=65552):
   upload?(route=="/durable/device/voice/audio-upload"&&payload.size()>=AudioMin+16&&payload.size()<=AudioMax+16&&!meta.empty()&&meta.size()<=1024):
   play?((route=="/durable/device/voice/audio-playback"||route=="/durable/device/voice/audio-playback-v2")&&json(512)):
   mode==Mode::Offer?(route=="/durable/device/voice/audio-offer"&&json(512)):(devicePath(route)&&json(8192));
  if(!clockSynced||!siteOrigin(approvedOrigin)||!valid||cap==0||cap>(play?AudioMax+28:audio?1024:14000)||
     (play&&heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)<AudioMax+28+4096)){reset();return 0;}
  if(client_&&origin_!=approvedOrigin){reset();return 0;}
  const std::string url=std::string(approvedOrigin)+std::string(route),metadata(meta);
  clearBuffer();buffer_.cap=cap;buffer_.start=esp_timer_get_time();buffer_.audio=audio;buffer_.idle=idle;buffer_.cancelled=idle?&idleCancelled_:nullptr;
  if(idle&&idleCancelled_&&idleCancelled_()){reset();return 0;}
  if(audio)buffer_.media.reserve(cap);
  if(!client_){
   esp_http_client_config_t config{};config.url=url.c_str();config.method=HTTP_METHOD_POST;config.timeout_ms=idle?3000:8000;config.is_async=idle;
   config.event_handler=durableHttpEvent;config.user_data=&buffer_;
   config.crt_bundle_attach=esp_crt_bundle_attach;config.disable_auto_redirect=true;config.max_redirection_count=0;
   config.max_authorization_retries=-1;config.buffer_size=2048;config.buffer_size_tx=2048;config.keep_alive_enable=true;
   client_=esp_http_client_init(&config);if(!client_){reset();return 0;}origin_=approvedOrigin;
  }else if(esp_http_client_set_url(client_,url.c_str())!=ESP_OK||esp_http_client_set_timeout_ms(client_,idle?3000:8000)!=ESP_OK){reset();return 0;}
  const bool configured=clearRequest()&&esp_http_client_set_header(client_,"Content-Type",frame||upload?"application/octet-stream":"application/json")==ESP_OK&&
   (!frame||esp_http_client_set_header(client_,"X-DD-Frame",metadata.c_str())==ESP_OK)&&
   (!upload||esp_http_client_set_header(client_,"X-DD-Native-Audio",metadata.c_str())==ESP_OK)&&
   esp_http_client_set_post_field(client_,payload.data(),payload.size())==ESP_OK;
  esp_err_t rc=ESP_FAIL;
  if(configured){
   if(idle){
    // Continue only the same nonblocking HTTPS state machine, never retry a
    // request. Check cancellation/absolute budget between would-block steps.
    for(;;){
     if(buffer_.bad||!requestBudgetAllows(esp_timer_get_time()-buffer_.start,true,idleCancelled_&&idleCancelled_())){buffer_.bad=true;break;}
     rc=esp_http_client_perform(client_);
     if(rc!=ESP_ERR_HTTP_EAGAIN)break;
     vTaskDelay(1);
    }
   }else rc=esp_http_client_perform(client_);
  }
  const int status=configured?esp_http_client_get_status_code(client_):0;
  const bool complete=configured&&esp_http_client_is_complete_data_received(client_);
  const bool keep=configured&&esp_http_client_is_persistent_connection(client_);
  const auto elapsed=esp_timer_get_time()-buffer_.start;
  const bool cleared=clearRequest();
  const bool success=status>=200&&status<300;
  const auto expected=play&&status==200?"application/octet-stream":"application/json";
  if(rc!=ESP_OK||!complete||!requestBudgetAllows(elapsed,idle,idle&&idleCancelled_&&idleCancelled_())||buffer_.bad||!buffer_.hasType||buffer_.type!=expected||status<200||status>=600||
    (status>=300&&status<400)||(audio?buffer_.media.empty():buffer_.data.empty())||!cleared){reset();return 0;}
  // Preserve a valid response while closing on server close / audio denial /
  // final playback. No retransmission even if a reused socket went stale.
  if(!keep||(audio&&(!success||play))){esp_http_client_cleanup(client_);client_=nullptr;origin_.clear();}
  return status;
 }
 public:
 void setIdleCancellation(std::function<bool()> cancelled){idleCancelled_=std::move(cancelled);}
 Reply post(std::string_view origin,std::string_view route,std::string_view json,size_t cap,bool clockSynced){
  Reply result;
  if(route=="/durable/device/idle/read"){
   // Keep the optional asynchronous connection independent of the normal
   // persistent TLS/voice session. Only this request can be cancelled.
   EspHttpsSession optional;optional.setIdleCancellation(idleCancelled_);
   result.status=optional.perform(origin,route,json,{},cap,clockSynced,Mode::Json);
   if(result.status)result.body=std::move(optional.buffer_.data);
   optional.reset();return result;
  }
  result.status=perform(origin,route,json,{},cap,clockSynced,Mode::Json);if(result.status)result.body=std::move(buffer_.data);clearBuffer();return result;
 }
 Reply postFrame(std::string_view origin,std::string_view meta,std::span<const uint8_t> wire,bool clockSynced){
  Reply result;result.status=perform(origin,"/durable/device/frame/upload",std::string_view(reinterpret_cast<const char*>(wire.data()),wire.size()),meta,160,clockSynced,Mode::Frame);if(result.status)result.body=std::move(buffer_.data);clearBuffer();return result;
 }
 NativeAudioHttpReply postAudio(std::string_view origin,std::string_view route,std::string_view json,std::span<const uint8_t> binary={},std::string_view meta={},bool clockSynced=true){
  NativeAudioHttpReply result;
  const bool upload=route=="/durable/device/voice/audio-upload",play=route=="/durable/device/voice/audio-playback"||route=="/durable/device/voice/audio-playback-v2";
  if((upload&&!json.empty())||(!upload&&(!binary.empty()||!meta.empty()))){reset();return result;}
  const auto payload=upload?std::string_view(reinterpret_cast<const char*>(binary.data()),binary.size()):json;
  result.status=perform(origin,route,payload,meta,play?AudioMax+28:1024,clockSynced,upload?Mode::Upload:play?Mode::Playback:Mode::Offer);
  if(result.status){result.bytes=std::move(buffer_.media);}
  clearBuffer();return result;
 }
};
inline Reply durableHttpsPost(std::string_view approvedOrigin,std::string_view route,std::string_view json,size_t maxResponse,bool clockSynced){
 EspHttpsSession session;return session.post(approvedOrigin,route,json,maxResponse,clockSynced);
}
}
