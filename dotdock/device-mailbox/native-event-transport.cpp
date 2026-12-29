#include "native-event-transport.hpp"
#include "esp_timer.h"
#include <memory>
#include <new>
extern "C" {
#include "esp_dns_resolve.h"
}
namespace ddmail {
bool CallbackSender::send(std::string_view envelope,const Key& key,std::string_view owner,std::string_view scope,std::string_view box,uint64_t now,std::string& receipt){
 receipt.clear();const int64_t start=esp_timer_get_time();
 if(now<lastUtc_||usedCount_>=used_.size())return false;
 lastUtc_=now;CallbackJob job;if(!parse_callback_job(envelope,key,owner,scope,box,now,job))return false;
 for(size_t i=0;i<usedCount_;++i)if(used_[i]==job.nonce)return false;
 // Reserve before any network call, including a failed/expired DNS or TLS
 // operation. A subsequent retry needs a new independently approved job.
 used_[usedCount_++]=job.nonce;
 const uint64_t budget=std::min<uint64_t>(9500,job.expires-now);
 if(!budget||start<0||start>INT64_MAX-int64_t(budget*1000))return false;
 auto* sta=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");if(!sta)return false;
 std::unique_ptr<dd_exchange_scratch> scratch(new(std::nothrow) dd_exchange_scratch{});
 if(!scratch)return false;
 const auto wire=job.request();dd_exchange_result result{};
 const bool sent=dd_esp_resolve_exchange(sta,&wire,start+int64_t(budget*1000),scratch.get(),&result);
 bool ok=false;const auto elapsed=esp_timer_get_time()-start;
 if(sent&&elapsed>=0&&elapsed<int64_t(budget*1000)&&result.body_offset<=sizeof scratch->response&&result.body_length<=sizeof scratch->response-result.body_offset){
  ok=make_callback_receipt(job,key,result.status,result.json?"application/json":"",std::span<const uint8_t>(scratch->response+result.body_offset,result.body_length),now+uint64_t(elapsed/1000),receipt);
 }
 wipe(std::span<uint8_t>(reinterpret_cast<uint8_t*>(scratch.get()),sizeof(dd_exchange_scratch)));
 return ok;
}
}
