#include <cassert>
#include <filesystem>
#include <memory>
#include <string>
#include <cstdio>
#include <cstdlib>
#include "support/fake_devices.hpp"
#include "support/fake_wifi.hpp"
#include "wisp/core/device_registry.hpp"
#include "wisp/core/storage_manager.hpp"
#include "wisp/core/event_bus.hpp"
#include "wisp/core/log.hpp"
#include "wisp/net/wifi_service.hpp"
int main(){
 using namespace wisp;
 char tmp[]="/tmp/dd-wifi-fixture-XXXXXX";assert(mkdtemp(tmp));
 {
 core::DeviceRegistry registry;core::EventBus bus;
 assert(registry.add(std::make_shared<test::FakeStorage>("storage.int",tmp,false)));
 core::StorageManager storage(registry,bus);assert(storage.init());bus.start();
 auto wifi=std::make_shared<test::FakeWifi>("net.wifi");
 wifi->networks={{"TestHome",-35,true}};wifi->passwords["TestHome"]="test-only-pass";
 log::init(64*1024);
 auto random=[](uint8_t* out,size_t n){for(size_t i=0;i<n;i++)out[i]=uint8_t(i+7);};
 auto build=[&]{return std::make_unique<net::WifiService>(wifi,storage,bus,random);};
 auto service=build();assert(service->init(0));assert(service->saved_ssids().empty());
 assert(!service->add_network("TestHome","short",0));assert(service->add_network("TestHome","test-only-pass",0));
 service->tick(0);service->tick(250);assert(service->status().state==net::WifiState::Connected);
 assert(service->status().ssid=="TestHome");service.reset();
 service=build();assert(service->init(1000));assert(service->saved_ssids()==std::vector<std::string>{"TestHome"});
 service->tick(1000);service->tick(1250);assert(service->status().state==net::WifiState::Connected);
 assert(service->forget_network("TestHome"));service.reset();
 service=build();assert(service->init(2000));assert(service->saved_ssids().empty());
 assert(log::ring_snapshot().find("test-only-pass")==std::string::npos);
 service.reset();bus.stop();
 }
 std::filesystem::remove_all(tmp);
 puts("PASS actual WifiService with fake radio: add, connect, reboot persistence, forget, no password in logs");
}
