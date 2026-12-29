#pragma once
#include "sealed-store.hpp"
#include "esp_wifi.h"
#include <cstring>
namespace ddprod {
// The Wi-Fi driver is kept in RAM mode. A successful, intentional provisioning
// session can save its proven credentials only through the protected wrapper.
// Do not persist on failed DHCP/authentication, and never log credentials.
inline bool applyWifiRam(const WifiCredentials& c){
 if(!c.ssidLen||c.ssidLen>32||c.passwordLen<8||c.passwordLen>64)return false;
 wifi_config_t cfg{};std::copy_n(c.ssid.begin(),c.ssidLen,cfg.sta.ssid);std::copy_n(c.password.begin(),c.passwordLen,cfg.sta.password);
 cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;cfg.sta.pmf_cfg.capable=true;
 const bool ok=esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK&&esp_wifi_set_config(WIFI_IF_STA,&cfg)==ESP_OK&&esp_wifi_connect()==ESP_OK;
 wipe(std::span<uint8_t>(reinterpret_cast<uint8_t*>(&cfg),sizeof cfg));return ok;
}
inline bool restoreWifi(WifiStore& s){WifiCredentials c;return s.load(c)==LoadResult::Found&&applyWifiRam(c);}
// Caller must correlate the actual station got-IP event to this exact local
// provisioning attempt. A prior/unrelated connected status is not enough.
inline bool saveVerifiedWifi(WifiStore& s,const WifiCredentials& c,bool matchingProvisioningDhcp){return matchingProvisioningDhcp&&s.save(c);}
}
