#pragma once
#include "durable-device.hpp"
#include "nvs.h"
namespace ddprod {
// Caller must open an already-initialized *protected* NVS partition and attest
// its protection using the actual board's boot security configuration. This
// adapter never initializes storage, writes key partitions, flashes, or burns
// eFuses. False/unknown protection fails closed. Plain NVS must not be passed
// as protected; synthetic bench storage uses a separate non-production path.
class NvsStore final:public ProtectedStore {
 nvs_handle_t h_;bool protected_;
 public:
 NvsStore(nvs_handle_t handle,bool verifiedProtected):h_(handle),protected_(verifiedProtected){}
 bool available()const override{return protected_&&h_!=0;}
 LoadResult load(Record& out) override {
   wipe(out);if(!available())return LoadResult::Error;
   size_t n=0;const auto err=nvs_get_blob(h_,"dd_link_v1",nullptr,&n);
   if(err==ESP_ERR_NVS_NOT_FOUND)return LoadResult::Missing;
   if(err!=ESP_OK||n!=out.size())return LoadResult::Error;
   if(nvs_get_blob(h_,"dd_link_v1",out.data(),&n)!=ESP_OK||n!=out.size()){wipe(out);return LoadResult::Error;}
   return LoadResult::Found;
 }
 bool replace(const Record& r) override {
   return available()&&nvs_set_blob(h_,"dd_link_v1",r.data(),r.size())==ESP_OK&&nvs_commit(h_)==ESP_OK;
 }
 bool erase() override {
   if(!available())return false;
   const auto err=nvs_erase_key(h_,"dd_link_v1");
   return (err==ESP_OK||err==ESP_ERR_NVS_NOT_FOUND)&&nvs_commit(h_)==ESP_OK;
 }
};
}
