// Native, outbound-only GitHub release OTA. Private dashboard/owner records,
// Wifi credentials, hardware fuses, partition table, bootloader and fonts
// are never touched. Disabled unless explicit public repo and public key.
#include "appliance_ota.hpp"
#include "../../dotdock/ota/ota_manifest.hpp"
#include "wisp/app/app.hpp"
#include "wisp/core/storage_worker.hpp"
#include "wisp/core/wakelock.hpp"
#include "wisp/core/firmware_image.hpp"
#include "wisp/shell/shell.hpp"
#include "wisp/shell/home.hpp"
#include "wisp/ui/ui_runtime.hpp"
#include "wisp/net/wifi_service.hpp"
#include "wisp/net/time_sync.hpp"
#include "wisp_board_desc.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_flash_encrypt.h"
#include "esp_secure_boot.h"
#include "esp-sealed-store.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_client.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs.h"
#include "psa/crypto.h"
#include "mbedtls/pk.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <strings.h>
#include <sys/time.h>

namespace ddappliance {
namespace {
std::mutex mtx;
OtaSnapshot snapshot;
enum class Cmd { None, Check, Install };
Cmd command=Cmd::None;
std::optional<ddota::Manifest> available;
std::atomic<bool> cancel_requested{false};
bool ready=false; // protected by mtx
// Once selected, boot data must not be changed by cancellation. It is
// synchronized with ota_cancel() under mtx.
bool selecting=false;
bool auto_enabled=false,check_running=false,check_automatic=false;
std::optional<bool> pending_auto;
bool pref_writing=false,pref_error=false;
uint32_t dismissed_sequence=0;
bool dismissal_dirty=false;
[[maybe_unused]] int64_t next_check=0;
#ifdef DOTDOCK_OTA_REPO
constexpr std::string_view repo=DOTDOCK_OTA_REPO;
#ifdef DOTDOCK_OTA_FALLBACK_REPO
constexpr std::string_view fallback_repo=DOTDOCK_OTA_FALLBACK_REPO;
#else
constexpr std::string_view fallback_repo{};
#endif
extern const unsigned char pub_start[] asm("_binary_dd_ota_manifest_pub_start");
extern const unsigned char pub_end[] asm("_binary_dd_ota_manifest_pub_end");
#endif
void state(OtaState s,std::string message,std::string version={},unsigned percent=0) {
    std::lock_guard lock(mtx);
    snapshot={s,std::move(version),std::move(message),percent,s==OtaState::Available};
}

#ifdef DOTDOCK_OTA_REPO
bool wait_flash(wisp::app::App& app,const std::function<void()>& job) {
    // Never queue pointers to ephemeral worker data with a timeout. Jobs
    // run on the internal-stack flash worker, interleaved with normal I/O.
    const auto result=wisp::core::call_on_worker<void>(app.storage_worker(),[&]{
        job();return wisp::Result<void>::ok();
    },wisp::core::IoLane::Bulk,2000);
    return bool(result);
}
bool layout_ok() {
    if(!ddprod::privateBootRoot(DOTDOCK_DURABLE_ROOT_SLOT,true)||!esp_efuse_is_flash_encryption_enabled()||
       std::string_view(wisp_board_desc.board)!=ddota::kBoard)return false;
    const auto* a=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,"ota_0");
    const auto* b=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,"ota_1");
    const auto* n=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS_KEYS,"nvs_keys");
    const auto* st=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,"storage");
    const auto* run=esp_ota_get_running_partition();
    return a&&b&&n&&st&&n->encrypted&&st->encrypted&&a->encrypted&&b->encrypted&&
        a->address==0x20000&&b->address==0x4a0000&&a->size==ddota::kSlotBytes&&b->size==ddota::kSlotBytes&&
        run&&(run->address==a->address||run->address==b->address);
}
bool read_floor(wisp::app::App& app,uint32_t& floor,bool reconcile,uint32_t running) {
    bool ok=false;floor=0;
    return wait_flash(app,[&]{
        nvs_handle_t n=0;
        if(nvs_open("dd_ota",reconcile?NVS_READWRITE:NVS_READONLY,&n)!=ESP_OK)return;
        const auto rc=nvs_get_u32(n,"floor",&floor);
        ok=(rc==ESP_OK||rc==ESP_ERR_NVS_NOT_FOUND)&&floor<=ddota::kMaxSequence;
        if(ok&&reconcile&&running>floor){
            ok=nvs_set_u32(n,"floor",running)==ESP_OK&&nvs_commit(n)==ESP_OK;
            if(ok)floor=running;
        }
        nvs_close(n);
    })&&ok;
}
bool read_preferences(wisp::app::App& app,bool& enabled,uint32_t& dismissed){
    bool ok=false;enabled=true;dismissed=0;
    return wait_flash(app,[&]{
        nvs_handle_t n=0;if(nvs_open("dd_ota",NVS_READONLY,&n)!=ESP_OK)return;
        uint8_t v=1;auto a=nvs_get_u8(n,"auto_check",&v);
        auto b=nvs_get_u32(n,"dismissed",&dismissed);
        ok=(a==ESP_OK||a==ESP_ERR_NVS_NOT_FOUND)&&v<=1&&
           (b==ESP_OK||b==ESP_ERR_NVS_NOT_FOUND)&&dismissed<=ddota::kMaxSequence;
        enabled=v==1;nvs_close(n);
    })&&ok;
}
bool write_preferences(wisp::app::App& app,std::optional<bool> enabled,std::optional<uint32_t> dismissed){
    bool ok=false;
    return wait_flash(app,[&]{
        nvs_handle_t n=0;if(nvs_open("dd_ota",NVS_READWRITE,&n)!=ESP_OK)return;
        ok=(!enabled||nvs_set_u8(n,"auto_check",*enabled?1:0)==ESP_OK)&&
           (!dismissed||nvs_set_u32(n,"dismissed",*dismissed)==ESP_OK)&&nvs_commit(n)==ESP_OK;
        nvs_close(n);
    })&&ok;
}
bool clock_online(wisp::app::App& app) {
    timeval t{};
    return app.wifi()&&app.wifi()->status().state==wisp::net::WifiState::Connected&&
           app.time_sync()&&app.time_sync()->status().synced&&gettimeofday(&t,nullptr)==0&&t.tv_sec>=1704067200;
}
struct PreservedState { bool linked=false; uint8_t saved_networks=0; };
bool preserved_state(wisp::app::App& app,PreservedState& out) {
    if(!app.wifi())return false;
    // Record only the count, never names, passwords, keys or owner data.
    const auto networks=app.wifi()->saved_ssids().size();
    if(networks>8)return false;
    out.saved_networks=static_cast<uint8_t>(networks);out.linked=false;
    bool ok=false;
    return wait_flash(app,[&]{
        nvs_handle_t h=0;
        auto rc=nvs_open("dd_secure",NVS_READONLY,&h);
        if(rc==ESP_ERR_NVS_NOT_FOUND){ok=true;return;}
        if(rc!=ESP_OK)return;
        ddprod::EspRawBlobStore raw(h);
        ddprod::SealedRecords records(raw,ddprod::espSealedCrypto(DOTDOCK_DURABLE_ROOT_SLOT,true),true);
        ddprod::SealedLinkStore links(records);
        ddprod::Record record{};
        const auto status=links.load(record);
        ok=status!=ddprod::LoadResult::Error;out.linked=status==ddprod::LoadResult::Found;
        ddprod::wipe(record);nvs_close(h);
    })&&ok;
}
bool remember_expected_boot(wisp::app::App& app,uint32_t sequence,const PreservedState& value,bool bootstrap) {
    const auto packed=ddota::boot_expectation(sequence,value.saved_networks,value.linked,bootstrap);
    if(!packed)return false;
    bool ok=false;
    return wait_flash(app,[&]{
        nvs_handle_t h=0;if(nvs_open("dd_ota",NVS_READWRITE,&h)!=ESP_OK)return;
        ok=nvs_set_u64(h,"staged",packed)==ESP_OK&&nvs_commit(h)==ESP_OK;nvs_close(h);
    })&&ok;
}
bool expected_boot_matches(wisp::app::App& app,uint32_t sequence,uint32_t floor,const PreservedState& value) {
    uint64_t packed=0;bool ok=false;
    if(!wait_flash(app,[&]{
        nvs_handle_t h=0;if(nvs_open("dd_ota",NVS_READONLY,&h)!=ESP_OK)return;
        ok=nvs_get_u64(h,"staged",&packed)==ESP_OK;nvs_close(h);
    })||!ok)return false;
    return ddota::pending_boot_accepts(packed,sequence,floor,value.saved_networks,value.linked);
}
void clear_expected_boot(wisp::app::App& app){
    (void)wait_flash(app,[&]{
        nvs_handle_t h=0;if(nvs_open("dd_ota",NVS_READWRITE,&h)!=ESP_OK)return;
        if(nvs_erase_key(h,"staged")==ESP_OK)(void)nvs_commit(h);
        nvs_close(h);
    });
}
bool valid_running_slot(){
    const auto* run=esp_ota_get_running_partition();
    const auto* selected=esp_ota_get_boot_partition();
    esp_ota_img_states_t what=ESP_OTA_IMG_UNDEFINED;
    return run&&selected&&run->address==selected->address&&esp_ota_get_state_partition(run,&what)==ESP_OK&&what==ESP_OTA_IMG_VALID;
}
bool verify_manifest(const ddota::Manifest& manifest) {
    if(!ddota::feed_allowed(manifest.feed,repo,fallback_repo)||psa_crypto_init()!=PSA_SUCCESS)return false;
    unsigned char digest[32]{};size_t len=0;
    if(psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(manifest.signed_text.data()),
       manifest.signed_text.size(),digest,sizeof(digest),&len)!=PSA_SUCCESS||len!=sizeof(digest))return false;
    mbedtls_pk_context pk;mbedtls_pk_init(&pk);
    const size_t n=static_cast<size_t>(pub_end-pub_start);
    const bool ok=n>0&&n<=1024&&mbedtls_pk_parse_public_key(&pk,pub_start,n)==0&&
      mbedtls_pk_get_bitlen(&pk)==3072&&
      mbedtls_pk_can_do_psa(&pk,PSA_ALG_RSA_PKCS1V15_SIGN(PSA_ALG_SHA_256),PSA_KEY_USAGE_VERIFY_HASH)&&
      mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,digest,sizeof(digest),manifest.signature.data(),manifest.signature.size())==0;
    mbedtls_pk_free(&pk);return ok;
}
struct Headers {std::string location;bool bad=false,encoded=false,location_seen=false;};
esp_err_t on_http(esp_http_client_event_t* e) {
    if(!e||!e->user_data)return ESP_FAIL;
    auto& h=*static_cast<Headers*>(e->user_data);
    if(e->event_id==HTTP_EVENT_ON_HEADER&&e->header_key){
        if(strcasecmp(e->header_key,"Location")==0){
            if(h.location_seen||!e->header_value||strnlen(e->header_value,4097)>4096){h.bad=true;return ESP_FAIL;}
            h.location_seen=true;h.location=e->header_value;
        }
        if(strcasecmp(e->header_key,"Content-Encoding")==0){
            if(h.encoded||!e->header_value||strcasecmp(e->header_value,"identity")!=0){h.bad=true;return ESP_FAIL;}
            h.encoded=true;
        }
    }
    return ESP_OK;
}
class HttpGet {
public:
    ~HttpGet(){close();}
    void close(){if(c_){esp_http_client_close(c_);esp_http_client_cleanup(c_);c_=nullptr;}}
    bool open(std::string url,std::string_view feed,bool manifest,uint32_t expected,int64_t deadline){
        if(!ddota::feed_allowed(feed,repo,fallback_repo))return false;
        deadline_=deadline;
        for(unsigned redirects=0;redirects<=4;redirects++){
            if(cancel_requested||esp_timer_get_time()>=deadline_)return false;
            close();headers_={};
            esp_http_client_config_t cfg{};
            cfg.url=url.c_str();cfg.method=HTTP_METHOD_GET;
            cfg.timeout_ms=manifest?4000:10000;cfg.event_handler=on_http;cfg.user_data=&headers_;
            cfg.crt_bundle_attach=esp_crt_bundle_attach;cfg.disable_auto_redirect=true;
            cfg.max_redirection_count=0;cfg.buffer_size=4096;cfg.buffer_size_tx=1024;
            c_=esp_http_client_init(&cfg);
            if(!c_)return false;
            if(esp_http_client_set_header(c_,"Accept-Encoding","identity")!=ESP_OK||
               esp_http_client_open(c_,0)!=ESP_OK)return false;
            const auto length=esp_http_client_fetch_headers(c_);
            const int code=esp_http_client_get_status_code(c_);
            if(headers_.bad)return false;
            if(code==301||code==302||code==303||code==307||code==308){
                if(!ddota::redirect_allowed(headers_.location,feed,manifest))return false;
                url=headers_.location;continue;
            }
            if(code!=200||length<0)return false;
            // GitHub release CDN sends Content-Length; permit chunked with
            // the same exact bytes/deadline checks below. No implicit
            // EOF-delimited downloads and no compression.
            bool chunked=esp_http_client_is_chunked_response(c_);
            if(!chunked&&(length<=0||(manifest?length>ddota::kManifestMaxBytes:length!=expected)))return false;
            return true;
        }
        return false;
    }
    int read(char* buffer,size_t cap){
        if(cancel_requested||esp_timer_get_time()>=deadline_)return -1;
        return esp_http_client_read(c_,buffer,cap);
    }
    bool complete()const{return c_&&esp_http_client_is_complete_data_received(c_);}
private:
    esp_http_client_handle_t c_=nullptr;
    Headers headers_;
    int64_t deadline_=0;
};
bool fetch_manifest(ddota::Manifest& m,std::string_view feed) {
    if(!ddota::feed_allowed(feed,repo,fallback_repo))return false;
    HttpGet get;
    if(!get.open(ddota::manifest_url(feed),feed,true,0,esp_timer_get_time()+45000000))return false;
    std::string raw;raw.reserve(ddota::kManifestMaxBytes);
    char b[512];
    for(;;){
        auto n=get.read(b,sizeof(b));
        if(n<0)return false;
        if(n==0)break;
        if(size_t(n)>ddota::kManifestMaxBytes-raw.size())return false;
        raw.append(b,static_cast<size_t>(n));
    }
    return get.complete()&&ddota::parse_manifest(raw,m)&&m.feed==feed&&verify_manifest(m);
}
class UpdateWriter {
public:
    explicit UpdateWriter(wisp::app::App& app):app_(app){}
    ~UpdateWriter(){abort();}
    void abort(){if(active_){(void)wait_flash(app_,[&]{esp_ota_abort(handle_);});active_=false;}}
    bool begin(){
        bool ok=false;
        if(!wait_flash(app_,[&]{
            target_=esp_ota_get_next_update_partition(nullptr);
            const auto* run=esp_ota_get_running_partition();
            if(!valid_running_slot()||!target_||!run||target_->address==run->address||target_->size!=ddota::kSlotBytes||!target_->encrypted||
               (target_->address!=0x20000&&target_->address!=0x4a0000))return;
            ok=esp_ota_begin(target_,OTA_WITH_SEQUENTIAL_WRITES,&handle_)==ESP_OK; active_=ok;
        }))return false;
        return ok;
    }
    bool write(std::span<const uint8_t> chunk){
        bool ok=false;
        return active_&&wait_flash(app_,[&]{ok=esp_ota_write(handle_,chunk.data(),chunk.size())==ESP_OK;})&&ok;
    }
    bool finish(){
        bool ok=false;
        return active_&&wait_flash(app_,[&]{auto rc=esp_ota_end(handle_);active_=false;ok=rc==ESP_OK;})&&ok;
    }
    bool select(){
        bool ok=false;
        return target_&&wait_flash(app_,[&]{ok=esp_ota_set_boot_partition(target_)==ESP_OK;})&&ok;
    }
private:
    wisp::app::App& app_;const esp_partition_t* target_=nullptr;
    esp_ota_handle_t handle_=0;bool active_=false;
};
struct Hash {
    psa_hash_operation_t op=PSA_HASH_OPERATION_INIT;
    ~Hash(){psa_hash_abort(&op);}
};
bool install(wisp::app::App& app,const ddota::Manifest& m) {
    HttpGet get;
    if(!ddota::feed_allowed(m.feed,repo,fallback_repo)||
       !get.open(ddota::asset_url(m.feed,m.sequence),m.feed,false,m.size,esp_timer_get_time()+180000000))return false;
    auto freebuf=[](uint8_t* p){heap_caps_free(p);};
    std::unique_ptr<uint8_t,decltype(freebuf)> data(
        static_cast<uint8_t*>(heap_caps_malloc(4096,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),freebuf);
    if(!data)return false;
    Hash hash;
    if(psa_crypto_init()!=PSA_SUCCESS||psa_hash_setup(&hash.op,PSA_ALG_SHA_256)!=PSA_SUCCESS)return false;
    // Read and identify image before erasing any slot. Version in the
    // signed manifest must match the ESP app descriptor byte for byte.
    size_t head=0;
    while(head<wisp::core::kFirmwareHeadBytes){
        int n=get.read(reinterpret_cast<char*>(data.get()+head),wisp::core::kFirmwareHeadBytes-head);
        if(n<=0)return false;
        head+=n;
    }
    auto info=wisp::core::parse_firmware_head({data.get(),head});
    if(!info||!wisp::core::matches_target(info.value(),{"wisp",std::string(ddota::kBoard),9})||
       info.value().version!=m.version)return false;
    if(cancel_requested)return false;
    UpdateWriter writer(app);
    if(!writer.begin()||psa_hash_update(&hash.op,data.get(),head)!=PSA_SUCCESS||!writer.write({data.get(),head}))return false;
    uint32_t total=head;unsigned last_percent=0;
    while(total<m.size){
        int n=get.read(reinterpret_cast<char*>(data.get()),std::min<size_t>(4096,m.size-total));
        if(n<=0||uint32_t(n)>m.size-total||
           psa_hash_update(&hash.op,data.get(),n)!=PSA_SUCCESS||!writer.write({data.get(),static_cast<size_t>(n)}))return false;
        total+=n;const auto percent=unsigned(100ull*total/m.size);
        if(percent!=last_percent){state(OtaState::Downloading,"Keep device powered",m.version,percent);last_percent=percent;}
    }
    // Reject surplus bytes (including a wrong length in chunked transfer).
    if(get.read(reinterpret_cast<char*>(data.get()),1)!=0||!get.complete())return false;
    get.close();
    std::array<uint8_t,32> digest{};size_t out_len=0;
    state(OtaState::Verifying,"Verifying signature and SHA-256",m.version,100);
    if(cancel_requested||psa_hash_finish(&hash.op,digest.data(),digest.size(),&out_len)!=PSA_SUCCESS||
       out_len!=digest.size()||digest!=m.digest)return false;
    // ESP-IDF independently verifies secure boot (including the boot
    // signature against the already provisioned hardware trust key).
    if(!writer.finish())return false;
    PreservedState before{};
    if(!preserved_state(app,before)||!remember_expected_boot(app,m.sequence,before,false))return false;
    {
        std::lock_guard lock(mtx);
        if(cancel_requested)return false;
        selecting=true;
    }
    if(!writer.select())return false;
    state(OtaState::Restarting,"Restarting into verified update",m.version,100);
    vTaskDelay(pdMS_TO_TICKS(800));
    esp_restart();
    return false;
}
void check_task(void* arg){
    auto& app=*static_cast<wisp::app::App*>(arg);
    {
        wisp::core::WakeLock network(app.wakelocks(),"system.dotdock.ota.check",wisp::core::WakeLockKind::Network,"check signed update");
        wisp::core::WakeLock cpu(app.wakelocks(),"system.dotdock.ota.check",wisp::core::WakeLockKind::Cpu,"check signed update");
        uint32_t running=0,floor=0;
        bool ok=!cancel_requested&&layout_ok()&&clock_online(app)&&
            ddota::version_seq(esp_app_get_description()->version,running)&&read_floor(app,floor,false,running);
        ddota::Manifest found;
        if(ok){
            ok=fetch_manifest(found,repo);
            if(!fallback_repo.empty()&&!cancel_requested&&(!ok||!ddota::newer(found,running,floor))){
                ddota::Manifest alternative;
                if(fetch_manifest(alternative,fallback_repo)){
                    if(!ok||alternative.sequence>found.sequence)found=std::move(alternative);
                    ok=true;
                }
            }
        }
        std::lock_guard lock(mtx);
        const bool canceled=cancel_requested.load();
        const bool success=ok&&!canceled;
        if(success&&ddota::newer(found,running,floor)&&(!available||found.sequence>available->sequence))
            available=std::move(found);
        if(available){
            snapshot={OtaState::Available,available->version,"Signed update available",0,true};
        }else if(success)snapshot={OtaState::Current,esp_app_get_description()->version,"No newer signed update",0,false};
        else if(canceled)snapshot={OtaState::Idle,esp_app_get_description()->version,"Check deferred; you can check again",0,false};
        else snapshot={OtaState::Failed,esp_app_get_description()->version,"Could not check signed releases",0,false};
        next_check=esp_timer_get_time()+(success?ddota::kPeriodicCheckUs:ddota::kRetryCheckUs);
        check_running=false;check_automatic=false;cancel_requested=false;
    }
    vTaskDelete(nullptr);
}
#endif
}
OtaSnapshot ota_snapshot(){
    std::lock_guard lock(mtx);auto result=snapshot;result.configured=ready;
    result.checking=snapshot.state==OtaState::Checking;
    result.auto_enabled=pending_auto.value_or(auto_enabled);
    result.auto_saving=pending_auto.has_value()||pref_writing;result.pref_error=pref_error;
    result.banner=available&&ddota::show_banner(available->sequence,dismissed_sequence);
    return result;
}
bool ota_pending(){std::lock_guard lock(mtx);return command==Cmd::Install;}
void ota_interrupt_check(){
    std::lock_guard lock(mtx);
    if(check_running)cancel_requested=true;
}
bool ota_set_auto(bool enabled){
    std::lock_guard lock(mtx);
    if(!ready||pending_auto||pref_writing)return false;
    pending_auto=enabled;pref_error=false;
    if(!enabled&&check_automatic)cancel_requested=true;
    return true;
}
void ota_tick(wisp::app::App& app,bool idle){
#ifndef DOTDOCK_OTA_REPO
    (void)app;(void)idle;
#else
    if(!idle)return;
    std::optional<bool> write_auto;
    std::optional<uint32_t> write_dismissed;
    {
        std::lock_guard lock(mtx);
        if(!ready)return;
        if(pending_auto){write_auto=pending_auto;pref_writing=true;}
        if(dismissal_dirty){write_dismissed=dismissed_sequence;pref_writing=true;}
    }
    if(write_auto||write_dismissed){
        const bool ok=write_preferences(app,write_auto,write_dismissed);
        std::lock_guard lock(mtx);
        if(write_auto){
            if(ok){
                auto_enabled=*write_auto;
                if(auto_enabled)next_check=esp_timer_get_time()+ddota::kInitialCheckUs;
            }
            pending_auto.reset();
        }
        if(write_dismissed&&ok&&dismissed_sequence==*write_dismissed)dismissal_dirty=false;
        // Avoid retrying every tick on failed flash storage.
        if(write_dismissed&&!ok)dismissal_dirty=false;
        pref_writing=false;pref_error=!ok;
    }
    // No repeated Wi-Fi/time status sampling on every durable-loop tick.
    {
        std::lock_guard lock(mtx);
        if(command!=Cmd::Check&&(!auto_enabled||esp_timer_get_time()<next_check))return;
    }
    const bool online=clock_online(app);
    {
        std::lock_guard lock(mtx);
        if(!ready||check_running||command==Cmd::Install||
           snapshot.state==OtaState::Downloading||snapshot.state==OtaState::Verifying||snapshot.state==OtaState::Restarting)return;
        const bool manual=command==Cmd::Check;
        const auto now=esp_timer_get_time();
        if(!manual&&!ddota::auto_due(auto_enabled,idle,online,now,next_check))return;
        if(manual&&(cancel_requested||!online)){
            command=Cmd::None;
            if(available)snapshot={OtaState::Available,available->version,"Signed update available",0,true};
            else snapshot={OtaState::Idle,esp_app_get_description()->version,"Connect to trusted Wi-Fi, then check",0,false};
            cancel_requested=false;return;
        }
        command=Cmd::None;check_automatic=!manual;check_running=true;cancel_requested=false;
        snapshot={OtaState::Checking,{},"Checking GitHub",0,false};
    }
    // Independent low priority task: no blocking native audio or account
    // traffic. If Talk starts, its gesture cancels this bounded download.
    if(xTaskCreate(check_task,"dd_ota_check",12288,&app,2,nullptr)!=pdPASS){
        std::lock_guard lock(mtx);check_running=false;check_automatic=false;
        next_check=esp_timer_get_time()+ddota::kRetryCheckUs;
        if(available)snapshot={OtaState::Available,available->version,"Signed update available",0,true};
        else snapshot={OtaState::Failed,esp_app_get_description()->version,"Not enough memory to check",0,false};
    }
#endif
}
bool ota_request(bool install){
    std::lock_guard lock(mtx);
    if(!ready||command!=Cmd::None||snapshot.state==OtaState::Checking||
       snapshot.state==OtaState::Downloading||snapshot.state==OtaState::Verifying||
       snapshot.state==OtaState::Restarting)return false;
    if(install&&(!available||snapshot.state!=OtaState::Available))return false;
    cancel_requested=false;selecting=false;
    if(install){command=Cmd::Install;snapshot.state=OtaState::Downloading;snapshot.message="Waiting for network";snapshot.can_install=false;}
    else {command=Cmd::Check;snapshot={OtaState::Checking,{},"Checking GitHub",0,false};}
    return true;
}
bool ota_cancel(){
    std::lock_guard lock(mtx);
    if(selecting||snapshot.state==OtaState::Restarting)return false;
    if(snapshot.state==OtaState::Checking||snapshot.state==OtaState::Downloading||snapshot.state==OtaState::Verifying) {
        cancel_requested=true;
        // If queued, no service is in flight; the command consumes the
        // cancellation itself (it won't attempt network/erase).
        return true;
    }
    if(snapshot.state==OtaState::Available&&available){
        dismissed_sequence=std::max(dismissed_sequence,available->sequence);dismissal_dirty=true;pref_error=false;
        snapshot.message="Update postponed; install anytime";return true;
    }
    return false;
}
void ota_init(wisp::app::App& app){
#ifndef DOTDOCK_OTA_REPO
    (void)app;state(OtaState::Unconfigured,"Updates not configured");return;
#else
    uint32_t running=0,floor=0;esp_ota_img_states_t boot=ESP_OTA_IMG_UNDEFINED;
    const auto* part=esp_ota_get_running_partition();
    esp_err_t boot_rc=ESP_ERR_INVALID_ARG;
    if(!wait_flash(app,[&]{if(part)boot_rc=esp_ota_get_state_partition(part,&boot);})){
        state(OtaState::Unconfigured,"Update safety check failed");return;
    }
    const bool have_state=boot_rc==ESP_OK;
    const bool pending=have_state&&boot==ESP_OTA_IMG_PENDING_VERIFY;
    PreservedState retained{};
    bool healthy=layout_ok()&&ddota::feed_pair_valid(repo,fallback_repo)&&ddota::version_seq(esp_app_get_description()->version,running)&&
      app.ui()&&app.shell()&&app.shell()->home();
    if(healthy){
        bool painted=false;
        app.ui()->run_blocking([&]{painted=app.ui()->verify_full_panel_frame();});
        healthy=painted&&preserved_state(app,retained);
        if(healthy) {
            bool floor_ok=read_floor(app,floor,false,running);
            // Fresh USB bootstrap creates the initial protected floor;
            // pending OTA must already have one from the previous app.
            if(!floor_ok&&!pending)floor_ok=read_floor(app,floor,true,running);
            healthy=floor_ok;
        }
    }
    if(pending){
        // For an actual OTA, confirm the exact expected sequence, saved
        // Wi-Fi count and link presence before accepting the new slot.
        // The bootstrap flag handles a power interruption between preparing
        // the SAME running slot's metadata and marking it valid.
        if(healthy&&expected_boot_matches(app,running,floor,retained)){
            bool marked=false;
            healthy=wait_flash(app,[&]{marked=esp_ota_mark_app_valid_cancel_rollback()==ESP_OK;})&&marked;
        }else healthy=false;
        if(!healthy){
            (void)wait_flash(app,[&]{esp_ota_mark_app_invalid_rollback_and_reboot();});
            // If the ROM's own rollback API says there's no suitable app,
            // leave candidate pending for controlled recovery; never
            // force an eFuse or partition-table change.
            state(OtaState::Failed,"Rollback required");return;
        }
    }
    bool active_valid=false;
    if(healthy)healthy=wait_flash(app,[&]{active_valid=valid_running_slot();});
    if(!pending&&healthy&&!active_valid){
        // IDF v6.0.3 initially boots OTA0 when no factory/OTA metadata
        // exists. Confirm the physical current app and saved storage,
        // then establish metadata for THIS SAME slot only. The API
        // validates its full signed image before writing otadata; it
        // sets NEW, followed by mark-valid. Never bless invalid/aborted.
        if(!have_state&&boot_rc==ESP_ERR_NOT_FOUND){
            healthy=read_floor(app,floor,true,running)&&floor==running&&
                remember_expected_boot(app,running,retained,true);
            if(healthy){
                bool marked=false;
                healthy=wait_flash(app,[&]{
                    const auto* selected=esp_ota_get_boot_partition();
                    if(part&&selected&&part->address==selected->address&&
                       esp_ota_set_boot_partition(part)==ESP_OK)
                        marked=esp_ota_mark_app_valid_cancel_rollback()==ESP_OK;
                })&&marked;
            }
        }else if(have_state&&(boot==ESP_OTA_IMG_UNDEFINED||boot==ESP_OTA_IMG_NEW)){
            bool marked=false;
            healthy=wait_flash(app,[&]{
                const auto* selected=esp_ota_get_boot_partition();
                if(part&&selected&&part->address==selected->address)
                    marked=esp_ota_mark_app_valid_cancel_rollback()==ESP_OK;
            })&&marked;
        }else healthy=false;
    }
    active_valid=false;
    healthy=healthy&&wait_flash(app,[&]{active_valid=valid_running_slot();})&&active_valid;
    // Advance anti-rollback floor only after a healthy candidate boot is
    // accepted. Running version also remains a floor if commit is interrupted.
    if(!healthy||!read_floor(app,floor,true,running)){state(OtaState::Unconfigured,"Update safety check failed");return;}
    clear_expected_boot(app);
    bool enabled=false;uint32_t dismissed=0;
    const bool preferences_ok=read_preferences(app,enabled,dismissed);
    {std::lock_guard lock(mtx);ready=true;auto_enabled=preferences_ok&&enabled;
     dismissed_sequence=preferences_ok?dismissed:0;pref_error=!preferences_ok;next_check=esp_timer_get_time()+ddota::kInitialCheckUs;
     snapshot={OtaState::Idle,esp_app_get_description()->version,"Check for signed update",0,false};}
#endif
}
void ota_service(wisp::app::App& app){
#ifndef DOTDOCK_OTA_REPO
    (void)app;return;
#else
    Cmd cmd;std::optional<ddota::Manifest> m;
    {std::lock_guard lock(mtx);if(check_running||command!=Cmd::Install)return;cmd=command;command=Cmd::None;m=available;}
    if(cmd==Cmd::None)return;
    // UI remains responsive; existing durable transport worker waits.
    wisp::core::WakeLock a(app.wakelocks(),"system.dotdock.ota",wisp::core::WakeLockKind::Network,"firmware update");
    wisp::core::WakeLock b(app.wakelocks(),"system.dotdock.ota",wisp::core::WakeLockKind::Screen,"firmware update");
    wisp::core::WakeLock c(app.wakelocks(),"system.dotdock.ota",wisp::core::WakeLockKind::Cpu,"firmware update");
    bool ok=!cancel_requested&&layout_ok()&&clock_online(app);
    uint32_t running=0,floor=0;
    ok=ok&&ddota::version_seq(esp_app_get_description()->version,running)&&read_floor(app,floor,false,running);
    if(cmd==Cmd::Install&&ok&&m&&ddota::newer(*m,running,floor)&&verify_manifest(*m)) {
        (void)install(app,*m);
    }
    {std::lock_guard lock(mtx);available.reset();selecting=false;}
    if(cancel_requested)state(OtaState::Idle,"Update cancelled",esp_app_get_description()->version);
    else state(OtaState::Failed,"Update not applied; current firmware stays",esp_app_get_description()->version);
#endif
}
}
