#pragma once
#include "durable/durable-device.hpp"
#include "nvs.h"
#include "durable/sealed-store.hpp"
#include "esp_wifi.h"
#include <cstring>
// Public-info-only hardware-test profile. Deliberately NOT the protected
// production storage path. Stores only an individually revocable public
// Q&A device pairing; no account dashboard or credentials can use this build.
class PublicTestLinkStore final:public ddprod::ProtectedStore {
 nvs_handle_t h_;
 public:
 explicit PublicTestLinkStore(nvs_handle_t h):h_(h){}
 bool available()const override{return h_!=0;}
 ddprod::LoadResult load(ddprod::Record& out)override{
  ddprod::wipe(out);if(!available())return ddprod::LoadResult::Error;
  size_t n=out.size();auto e=nvs_get_blob(h_,"public_link_v1",out.data(),&n);if(e==ESP_ERR_NVS_NOT_FOUND)return ddprod::LoadResult::Missing;
  if(e!=ESP_OK||n!=out.size()){ddprod::wipe(out);return ddprod::LoadResult::Error;}return ddprod::LoadResult::Found;
 }
 bool replace(const ddprod::Record& r)override{return available()&&nvs_set_blob(h_,"public_link_v1",r.data(),r.size())==ESP_OK&&nvs_commit(h_)==ESP_OK;}
 bool erase()override{if(!available())return false;auto e=nvs_erase_key(h_,"public_link_v1");return(e==ESP_OK||e==ESP_ERR_NVS_NOT_FOUND)&&nvs_commit(h_)==ESP_OK;}
};

// Standard NVS Wi-Fi record for this physically controlled public test board.
// Real customer firmware uses sealed-store.hpp / esp-protected-wifi.hpp.
inline bool publicTestSaveWifi(const wifi_config_t& cfg){
 const size_t sl=strnlen(reinterpret_cast<const char*>(cfg.sta.ssid),sizeof cfg.sta.ssid),pl=strnlen(reinterpret_cast<const char*>(cfg.sta.password),sizeof cfg.sta.password);
 ddprod::WifiCredentials c;if(!c.set(std::string_view(reinterpret_cast<const char*>(cfg.sta.ssid),sl),std::string_view(reinterpret_cast<const char*>(cfg.sta.password),pl)))return false;
 ddprod::WifiRecord r{};r[0]='D';r[1]='D';r[2]='W';r[3]=1;r[4]=c.ssidLen;r[5]=c.passwordLen;std::copy(c.ssid.begin(),c.ssid.end(),r.begin()+6);std::copy(c.password.begin(),c.password.end(),r.begin()+38);
 nvs_handle_t h=0;const bool opened=nvs_open("dd_pubbench",NVS_READWRITE,&h)==ESP_OK;
 const bool saved=opened&&nvs_set_blob(h,"public_wifi_v1",r.data(),r.size())==ESP_OK&&nvs_commit(h)==ESP_OK;if(opened)nvs_close(h);ddprod::wipe(r);return saved;
}
inline bool publicTestLoadWifi(wifi_config_t& cfg){
 ddprod::WifiRecord r{};nvs_handle_t h=0;if(nvs_open("dd_pubbench",NVS_READONLY,&h)!=ESP_OK)return false;
 size_t n=r.size();const auto rc=nvs_get_blob(h,"public_wifi_v1",r.data(),&n);nvs_close(h);ddprod::WifiCredentials c;
 const bool ok=rc==ESP_OK&&n==r.size()&&r[0]=='D'&&r[1]=='D'&&r[2]=='W'&&r[3]==1&&r[4]>0&&r[4]<=32&&r[5]>=8&&r[5]<=64&&c.set(std::string_view(reinterpret_cast<const char*>(r.data()+6),r[4]),std::string_view(reinterpret_cast<const char*>(r.data()+38),r[5]));
 ddprod::wipe(r);if(!ok)return false;cfg={};std::copy_n(c.ssid.begin(),c.ssidLen,cfg.sta.ssid);std::copy_n(c.password.begin(),c.passwordLen,cfg.sta.password);cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;cfg.sta.pmf_cfg.capable=true;return true;
}
