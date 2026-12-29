// Physical touchscreen production candidate. Never export private pixels or
// store plaintext link keys. Requires separately commissioned hardware root,
// secure boot and encrypted storage. No eFuse/bootloader/partition writes here.
#include "appliance_durable.hpp"
#include "appliance_ota.hpp"
#include "native-runtime.hpp"
#include "esp-sealed-store.hpp"
#include "pinned-app-store.hpp"
#include "wisp/shell/dotdock_public_app.hpp"
#include "wisp/core/storage_worker.hpp"
#ifdef DOTDOCK_OWNER_GATEWAY_SELECTION
#include "sealed-origin.hpp"
#include "esp_system.h"
#endif
#include "esp_flash_encrypt.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "wisp/app/app.hpp"
#include "wisp/app/power_manager.hpp"
#include "wisp/core/wakelock.hpp"
#include "wisp/shell/home.hpp"
#include "wisp/shell/shell.hpp"
#include "wisp/ui/ui_runtime.hpp"
#include "wisp/net/wifi_service.hpp"
#include "wisp/net/time_sync.hpp"
#include "wisp/hal/audio.hpp"
#include "wisp/os/large.hpp"
#include "native-audio-wire.hpp"
#include <atomic>
#include <mutex>
#include <new>
#include <sys/time.h>
namespace ddappliance {
namespace {
using Home=wisp::shell::DotDockHome;
using Action=Home::PairAction;
using Ui=Home::PairUi;
using Voice=Home::DurableVoiceUi;
constexpr auto Origin=DOTDOCK_DURABLE_ORIGIN;
// This must be absent for the public commissioning build. Only the separately
// verified protected device gateway may be supplied; never the public relay.
#ifdef DOTDOCK_PROTECTED_WORK_ORIGIN
constexpr std::string_view ProtectedWorkOrigin=DOTDOCK_PROTECTED_WORK_ORIGIN;
static_assert(ProtectedWorkOrigin==std::string_view(Origin));
#else
constexpr std::string_view ProtectedWorkOrigin{};
#endif
constexpr unsigned Slot=DOTDOCK_DURABLE_ROOT_SLOT;
struct Command{Action action;unsigned generation;};
QueueHandle_t queue=nullptr;
struct AppsCommand { Home::AppsAction action;unsigned index,generation;Home::SavedApp app;};
QueueHandle_t appsQueue=nullptr;
#ifdef DOTDOCK_OWNER_GATEWAY_SELECTION
struct OriginCommand{std::array<char,161> origin{};};
QueueHandle_t originQueue=nullptr;
#endif
std::atomic<unsigned> current{0};
// UI gesture only: 0 idle, 1 explicitly recording, 2 stopped, 3 cancelled.
// No always-on or remote microphone; only the actual native Talk control.
std::atomic<unsigned> captureState{0};
std::atomic<bool> nativeReady{false},captureInFlight{false},captureLimit{false},captureCancelled{false},voiceCancelRequested{false},unlinkRequested{false};
TaskHandle_t captureTask=nullptr;QueueHandle_t captureResults=nullptr;
std::mutex gestureGate;
struct CapturePacket {wisp::os::LargeBuffer data;};

using Gesture=Home::NativeAudioGesture;
bool audioGesture(Gesture action){
 std::lock_guard lock(gestureGate);
 if(action==Gesture::Start){
  unsigned expected=0;if(!captureTask||!nativeReady.exchange(false)||!captureState.compare_exchange_strong(expected,1))return false;
  ota_interrupt_check();captureLimit.store(false);captureCancelled.store(false);voiceCancelRequested.store(false);captureInFlight.store(true);xTaskNotifyGive(captureTask);return true;
 }
 if(action==Gesture::Cancel){captureCancelled.store(true);voiceCancelRequested.store(true);return true;}
 unsigned expected=1;
 if(captureState.compare_exchange_strong(expected,action==Gesture::Stop?2:3))return true;
 return action==Gesture::Stop&&captureLimit.load();
}
wisp::os::LargeBuffer capture(wisp::app::App& app){
 wisp::core::WakeLock screen(app.wakelocks(),"system.dotdock.recording",wisp::core::WakeLockKind::Screen,"native voice recording");
 wisp::core::WakeLock cpu(app.wakelocks(),"system.dotdock.recording",wisp::core::WakeLockKind::Cpu,"native voice recording");
 auto audio=app.registry().get<wisp::hal::AudioIn>("audio_in.main");
 auto data=wisp::os::LargeBuffer::allocate(ddprod::AudioMax);size_t count=0;bool ok=data.ok()&&audio&&captureState.load()==1;
 if(ok)ok=bool(audio->open({16000,1}));
 if(ok){
  const auto start=esp_timer_get_time();
  while(captureState.load()==1&&!captureCancelled.load()&&count<160000&&esp_timer_get_time()-start<10000000){
   if(app.power_manager()&&app.power_manager()->standby()){captureCancelled.store(true);unsigned expected=1;captureState.compare_exchange_strong(expected,3);break;}
   const auto cap=std::min<size_t>(320,160000-count);
   const auto n=audio->read(reinterpret_cast<int16_t*>(data.data()+44)+count,cap);
   if(!n||n.value()>cap||!n.value()){ok=false;break;}count+=n.value();
  }
  audio->close();
 }
 // Never send a cancelled capture. At the 10s limit, submit only exactly
 // microphone samples acquired during the explicitly started recording.
 unsigned held=1;if(captureState.compare_exchange_strong(held,2))captureLimit.store(true);
 const auto state=captureState.exchange(0);
 if(!ok||state!=2||captureCancelled.load()||count<1600){if(data.ok())ddmail::wipe(data.span());return {};}
 data.truncate(44+count*2);if(!ddprod::wavHeader(data.span())){ddmail::wipe(data.span());return {};}return data;
}
void captureWorker(void* raw){
 auto& app=*static_cast<wisp::app::App*>(raw);
 for(;;){
  ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
  auto* p=new(std::nothrow) CapturePacket{capture(app)};
  if(!p||xQueueSend(captureResults,&p,0)!=pdTRUE){
   if(p){if(p->data.ok())ddmail::wipe(p->data.span());delete p;}
   captureState.store(0);captureInFlight.store(false);
  }
 }
}
uint64_t trustedNow(wisp::app::App& app);
bool play(wisp::app::App& app,std::vector<uint8_t>& raw,uint64_t expiry){
 const auto out=app.registry().get<wisp::hal::AudioOut>("audio_out.main");
 const auto started=trustedNow(app);bool ok=ddprod::withinReplyLease(started,expiry)&&!voiceCancelRequested.load()&&ddprod::validWav(raw)&&out&&bool(out->open({16000,1}));
 if(ok){size_t offset=0,n=(raw.size()-44)/2;while(offset<n&&!unlinkRequested.load()&&!voiceCancelRequested.load()){const auto now=trustedNow(app);if(!ddprod::withinReplyLease(now,expiry))break;const size_t cap=std::min<size_t>(320,n-offset);
   const auto count=out->write(reinterpret_cast<const int16_t*>(raw.data()+44)+offset,cap);
   if(!count||!count.value()||count.value()>cap){ok=false;break;}offset+=count.value();
  }if(offset<n)ok=false;out->close();}
 ddmail::wipe(raw);raw.clear();return ok;
}
bool securePanelReady(){
 const auto* storage=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,"storage");
 return ddprod::privateBootRoot(Slot,true)&&esp_efuse_is_flash_encryption_enabled()&&storage&&storage->encrypted;
}
wisp::shell::Home* panel(wisp::app::App& app){auto* s=app.shell();return s?s->home():nullptr;}
bool online(wisp::app::App& app){return app.wifi()&&app.wifi()->status().state==wisp::net::WifiState::Connected;}
uint64_t trustedNow(wisp::app::App& app){
 if(!online(app)||!app.time_sync()||!app.time_sync()->status().synced)return 0;
 timeval t{};if(gettimeofday(&t,nullptr)!=0||t.tv_sec<1704067200)return 0;
 return uint64_t(t.tv_sec)*1000+uint64_t(t.tv_usec)/1000;
}
void update(wisp::app::App& app,unsigned generation,Ui state,std::string payload={}){
 if(current.load()!=generation)return;
 (void)app.ui()->post([&app,generation,state,p=std::move(payload)]{if(current.load()==generation)if(auto* h=panel(app))h->dotdock_panel().pairing_qa_update(generation,state,p);});
}
void linked(wisp::app::App& app,bool on){
 (void)app.ui()->post([&app,on]{if(auto* h=panel(app))h->dotdock_panel().set_durable_device_link(on);});
}
void unlinkUi(wisp::app::App& app,Home::UnlinkUi state){
 app.ui()->run_blocking([&app,state]{if(auto* h=panel(app))h->dotdock_panel().set_durable_unlink_state(state);});
}
void voice(wisp::app::App& app,Voice state){
 app.ui()->run_blocking([&app,state]{if((state==Voice::WaitingNative||state==Voice::Connecting)&&voiceCancelRequested.load())return;if(auto* h=panel(app))h->dotdock_panel().set_durable_voice_state(state);});
}
void voiceStage(wisp::app::App& app,ddprod::VoicePollStage stage){
 const auto progress=stage==ddprod::VoicePollStage::Queued?Home::NativeVoiceProgress::Queued:
                     stage==ddprod::VoicePollStage::Processing?Home::NativeVoiceProgress::Processing:
                     stage==ddprod::VoicePollStage::Failed?Home::NativeVoiceProgress::Failed:Home::NativeVoiceProgress::Unknown;
 (void)app.ui()->post([&app,progress]{if(!voiceCancelRequested.load())if(auto* h=panel(app))h->dotdock_panel().set_native_voice_progress(progress);});
}
bool render(wisp::app::App& app,ddprod::NativeRuntime& runtime,std::string_view view,bool exactVoice){
 if(!securePanelReady()||unlinkRequested.load()||(exactVoice&&voiceCancelRequested.load()))return false;
 bool result=false;
 // Worker owns runtime, and is blocked while UI uses it. No concurrent
 // crypto or LVGL calls; never acknowledge mere layout or screenshot.
 app.ui()->run_blocking([&]{
  auto* h=panel(app);if(!h||!securePanelReady()||unlinkRequested.load()||(exactVoice&&voiceCancelRequested.load()))return;
  if(exactVoice&&lv_screen_active()!=h->screen())return;
  if(!runtime.renderPrivate(h->dotdock_panel(),view,true))return;
  result=!exactVoice||app.ui()->verify_full_panel_frame();
 });
 return result;
}
// Load a verified exact native reply only once. A transient flush failure
// must not reload the scene, reset a save offer, or falsely ACK a frame.
using ReplyAudio=Home::NativeReplyAudio;
void replyAudio(wisp::app::App& app,ReplyAudio state,std::string_view request){
 app.ui()->run_blocking([&app,state,request]{if(!unlinkRequested.load())if(auto* h=panel(app))if(h->dotdock_panel().voice_view_visible(request))h->dotdock_panel().set_native_reply_audio(state);});
}
bool loadNativeVoice(wisp::app::App& app,ddprod::NativeRuntime& runtime,std::string_view view,bool& painted){
 bool loaded=false;painted=false;
 if(!securePanelReady()||unlinkRequested.load()||voiceCancelRequested.load())return false;
 app.ui()->run_blocking([&]{
  auto* h=panel(app);if(!h||!securePanelReady()||unlinkRequested.load()||voiceCancelRequested.load()||lv_screen_active()!=h->screen())return;
  if(!runtime.renderPrivate(h->dotdock_panel(),view,true))return;
  loaded=true;h->dotdock_panel().set_native_reply_audio(ReplyAudio::Waiting);
  painted=app.ui()->verify_full_panel_frame();
 });return loaded;
}
bool verifyNativeVoice(wisp::app::App& app,ddprod::NativeRuntime& runtime){
 bool painted=false;
 app.ui()->run_blocking([&]{
  auto* h=panel(app);if(!h||!securePanelReady()||unlinkRequested.load()||voiceCancelRequested.load()||lv_screen_active()!=h->screen()||!h->dotdock_panel().voice_view_visible(runtime.voiceRequestId()))return;
  painted=app.ui()->verify_full_panel_frame();
 });return painted;
}
// Only the runtime worker owns the scope and command queue. The storage worker
// performs the bounded sealed-record I/O; UI never handles an owner identifier.
class AppLibrary {
 wisp::app::App& app_;ddprod::PinnedAppStore store_;ddprod::Apps apps_{};
 std::string scope_;unsigned generation_=0,hidden_=0;bool initialized_=false,clockKnown_=false;
 template<class F> bool flash(F&& f) {
  const auto result=wisp::core::call_on_worker<bool>(app_.storage_worker(),[&]{return wisp::Result<bool>::ok(f());});
  return result&&result.value();
 }
 bool valid(const ddprod::PinnedApp& a) {
  if(a.spec.empty())return true; // previously expired public title only
  auto parsed=wisp::shell::dotdock::validate_scene(a.spec);
  const auto* title=parsed?parsed.value().find("title"):nullptr;
  return wisp::shell::dotdock::public_snapshot(a.spec)&&title&&title->type()==wisp::Value::Type::String&&title->as_string()==a.title;
 }
 void publish(uint64_t now,std::string note={}) {
  Home::SavedApps visible{};
  for(unsigned i=0;i<visible.size();++i)visible[i]={apps_[i].title,ddprod::freshApp(apps_[i].issued,now)?apps_[i].spec:std::string{},apps_[i].issued};
  const bool linked=!scope_.empty()&&!unlinkRequested.load();
  app_.ui()->run_blocking([&]{if(auto* h=panel(app_))h->dotdock_panel().set_apps_state(hidden_,std::move(visible),generation_,linked,now,std::move(note));});
 }
 public:
 AppLibrary(wisp::app::App& app,ddprod::SealedRecords& records):app_(app),store_(records){}
 void clear(uint64_t now) {
  scope_.clear();++generation_;for(auto& a:apps_){for(volatile char& c:a.spec)c=0;a={};}
  const bool ok=flash([&]{return store_.clear();});publish(now,ok?"":"Could not erase saved apps; hidden.");
 }
 void sync(ddprod::NativeRuntime& runtime,uint64_t now){
  auto scope=runtime.appScope();
  if(!initialized_||scope!=scope_){
   const bool first=!initialized_;initialized_=true;clockKnown_=now!=0;
   for(auto& a:apps_){for(volatile char& c:a.spec)c=0;a={};}
   scope_=std::move(scope);++generation_;
   bool ok=flash([&]{
    if(first)hidden_=store_.hidden();
    if(scope_.empty())return store_.clear();
    bool good=true;
    for(unsigned i=0;i<apps_.size();++i){
     auto found=store_.load(i,scope_,apps_[i]);
     if(found==ddprod::LoadResult::Error||(found==ddprod::LoadResult::Found&&!valid(apps_[i]))){
      apps_[i]={};good=store_.remove(i)&&good;
     }
     if(now&&!apps_[i].spec.empty()&&!ddprod::freshApp(apps_[i].issued,now)){
      apps_[i].spec.clear();good=store_.save(i,scope_,apps_[i])&&good;
     }
    }return good;
   });
   if(!ok){for(auto& a:apps_)a={};}
   // The verified runtime owns this link state; update it before the app list.
   app_.ui()->run_blocking([&]{if(auto* h=panel(app_))h->dotdock_panel().set_durable_device_link(!scope_.empty());});
   publish(now,ok?"":"Saved apps unavailable.");
  }else if(!scope_.empty()&&now){
   bool changed=!clockKnown_;clockKnown_=true;
   bool ok=true;for(unsigned i=0;i<apps_.size();++i)if(!apps_[i].spec.empty()&&!ddprod::freshApp(apps_[i].issued,now)){
    for(volatile char& c:apps_[i].spec)c=0;
    apps_[i].spec.clear();
    ok=flash([&]{return store_.save(i,scope_,apps_[i]);})&&ok;changed=true;
   }
   if(changed)publish(now,ok?"":"Expired snapshot hidden.");
  }
 }
 void service(ddprod::NativeRuntime& runtime,uint64_t now){
  AppsCommand* raw=nullptr;
  while(appsQueue&&xQueueReceive(appsQueue,&raw,0)==pdTRUE){
   std::unique_ptr<AppsCommand> c(raw);if(!c)continue;
   bool ok=false;
   if(c->generation==generation_&&!unlinkRequested.load()&&!runtime.unlinkPending()&&!runtime.unlinkWriteFailed()){
    if(c->action==Home::AppsAction::Hide&&c->index<=15){
     ok=flash([&]{return store_.hide(c->index);});if(ok)hidden_=c->index;
    }else if(!scope_.empty()&&scope_==runtime.appScope()&&c->index<apps_.size()){
     if(c->action==Home::AppsAction::Remove){ok=flash([&]{return store_.remove(c->index);});if(ok)apps_[c->index]={};}
     else if(c->action==Home::AppsAction::Save){
      ddprod::PinnedApp candidate{std::move(c->app.title),std::move(c->app.spec),c->app.issued};
      if(!candidate.spec.empty()&&now>=candidate.issued&&now-candidate.issued<=120000&&valid(candidate)){
       ok=flash([&]{return store_.save(c->index,scope_,candidate);});if(ok)apps_[c->index]=std::move(candidate);
      }
      for(volatile char& ch:candidate.spec)ch=0;
     }
    }
   }
   for(volatile char& ch:c->app.spec)ch=0;
   if(!unlinkRequested.load())publish(now,ok?(c->action==Home::AppsAction::Save?"Saved to Apps":"Saved"):"Could not save app. Try again.");
  }
 }
};
void run(void* raw){
 auto& app=*static_cast<wisp::app::App*>(raw);
 nvs_handle_t nvs=0;
 if(!securePanelReady()||nvs_open("dd_secure",NVS_READWRITE,&nvs)!=ESP_OK){printf("DotDock secure setup required; link disabled\n");vTaskDelete(nullptr);return;}
 ddprod::EspRawBlobStore rawStore(nvs);
 ddprod::SealedRecords records(rawStore,ddprod::espSealedCrypto(Slot,true),true);
 ddprod::SealedLinkStore linkStore(records);
 #ifdef DOTDOCK_PROTECTED_DASHBOARD
 constexpr bool dashboardEnabled=true;
#else
 constexpr bool dashboardEnabled=false;
#endif
 std::string selectedOrigin(Origin);
#ifdef DOTDOCK_OWNER_GATEWAY_SELECTION
 ddprod::OriginStore originStore(records,linkStore,ddprod::espCrypto());
 // Missing legacy origin is migrated only with matching sealed link hash;
 // an unlinked generic build may boot with no selected origin.
 if(!originStore.resolve(Origin,selectedOrigin)){printf("DotDock account Site integrity check failed; link disabled\n");nvs_close(nvs);vTaskDelete(nullptr);return;}
 const std::string_view approvedOrigin(selectedOrigin);
#else
 const std::string_view approvedOrigin=ProtectedWorkOrigin;
#endif
 // In opt-in generic mode the only approved destination is the exact locally
 // confirmed Site. The independently owner-scoped backend still has to attest
 // hardware, grant each data scope, and arm voice; selection grants nothing.
 ddprod::NativeRuntime runtime(linkStore,selectedOrigin,[&app]{return trustedNow(app);},approvedOrigin,dashboardEnabled);
 linked(app,runtime.restore());AppLibrary apps(app,records);auto seen=runtime.enrollmentStep();unsigned generation=0;bool rendered=false,painted=false,loaded=false;uint64_t nextPlayback=0,nextFrame=0,answerDeadline=0,nextIdlePrefs=0;bool idleSnapshotActive=false;
#ifdef DOTDOCK_VOICE_PREWAKE
 bool intentAttempted=false;
#endif
 std::string pending,loadedRequest;
 if(runtime.nativeAudioEnabled()){
  captureResults=xQueueCreate(1,sizeof(CapturePacket*));
  if(captureResults&&xTaskCreate(captureWorker,"dd_capture",6144,&app,5,&captureTask)!=pdPASS){vQueueDelete(captureResults);captureResults=nullptr;captureTask=nullptr;}
 }
 app.ui()->run_blocking([&app,&runtime,&selectedOrigin]{if(auto* h=panel(app))h->dotdock_panel().set_durable_pairing([&app](Action a,unsigned g){
  if(a==Action::UnlinkConfirmed){unlinkRequested.store(true);nativeReady.store(false);unsigned held=1;captureState.compare_exchange_strong(held,3);return;}
  if(a==Action::Begin)current.store(g);
  if(a==Action::Cancel&&current.load()==g)current.store(0);
  Command c{a,g};if(xQueueSend(queue,&c,0)!=pdTRUE&&a!=Action::Cancel){if(auto* h=panel(app))h->dotdock_panel().set_durable_voice_state(Voice::Unavailable);}
 },selectedOrigin);
#ifdef DOTDOCK_OWNER_GATEWAY_SELECTION
 if(originQueue)if(auto* h=panel(app))h->dotdock_panel().set_durable_site_selector([](std::string origin){
  if(!ddprod::ownerGatewayOrigin(origin)||origin.size()>160)return false;
  OriginCommand c;std::copy(origin.begin(),origin.end(),c.origin.begin());return xQueueSend(originQueue,&c,0)==pdTRUE;
 });
#endif
 if(runtime.nativeAudioEnabled()&&captureTask)if(auto* h=panel(app))h->dotdock_panel().set_native_audio_gesture(audioGesture);
 if(appsQueue)if(auto* h=panel(app))h->dotdock_panel().set_apps_manager([](Home::AppsAction action,unsigned index,unsigned generation,Home::SavedApp item){
  auto* command=new(std::nothrow) AppsCommand{action,index,generation,std::move(item)};
  if(!command)return false;
  if(xQueueSend(appsQueue,&command,0)==pdTRUE)return true;
  for(volatile char& c:command->app.spec)c=0;
  delete command;return false;
 });
 if(auto* h=panel(app))h->dotdock_panel().set_software_update([]{
  const auto status=ota_snapshot();
  return Home::SoftwareUpdateStatus{
     .configured=status.configured,
     .busy=status.state==OtaState::Checking||status.state==OtaState::Downloading||status.state==OtaState::Verifying,
     .available=status.can_install,
     .restarting=status.state==OtaState::Restarting,
     .checking=status.checking,.auto_enabled=status.auto_enabled,.auto_saving=status.auto_saving,.banner=status.banner,.pref_error=status.pref_error,
     .percent=status.percent,.version=status.version,.message=status.message};
 },[](Home::SoftwareUpdateAction action){
    if(action==Home::SoftwareUpdateAction::Cancel)return ota_cancel();
    if(action==Home::SoftwareUpdateAction::AutoOn)return ota_set_auto(true);
    if(action==Home::SoftwareUpdateAction::AutoOff)return ota_set_auto(false);
    return ota_request(action==Home::SoftwareUpdateAction::Install);
 });
 });
 apps.sync(runtime,trustedNow(app));
 bool unlinking=runtime.unlinkPending();
 if(unlinking)unlinkUi(app,Home::UnlinkUi::Pending);
 for(;;){
  if(unlinkRequested.exchange(false)){
   ota_interrupt_check();
   nativeReady.store(false);unsigned held=1;captureState.compare_exchange_strong(held,3);
   for(volatile char& ch:pending){ch=0;}pending.clear();rendered=painted=loaded=false;nextPlayback=nextFrame=answerDeadline=0;
   unlinking=true;
   apps.clear(trustedNow(app));
   unlinkUi(app,runtime.beginUnlink()?Home::UnlinkUi::Pending:Home::UnlinkUi::Failed);
  }
  Command c{};
  while(xQueueReceive(queue,&c,0)==pdTRUE){
   if(unlinking||runtime.unlinkPending()||runtime.unlinkWriteFailed())continue;
   if(c.action==Action::Begin&&current.load()==c.generation){
    ota_interrupt_check();generation=c.generation;if(trustedNow(app)&&runtime.startEnrollment()){seen=runtime.enrollmentStep();update(app,generation,Ui::Offer,runtime.offer());}else update(app,generation,Ui::Failed);
   }else if(c.action==Action::CompareConfirmed&&generation==c.generation&&current.load()==generation){
    if(!runtime.compare(runtime.compareCode()))update(app,generation,Ui::Failed);
    seen=runtime.enrollmentStep();
   }else if(c.action==Action::Cancel&&generation==c.generation){runtime.cancelEnrollment();seen=runtime.enrollmentStep();}
   else if(c.action==Action::Sample&&runtime.isLinked()&&!runtime.nativeAudioEnabled()){
    const bool was=runtime.waitingVoice(),ok=was||runtime.pushToTalk();
    if(!was){rendered=false;pending.clear();}
    voice(app,ok?Voice::WaitingPhone:Voice::Unavailable);
   }
  }
  if(!securePanelReady()){nativeReady.store(false);captureState.store(3);linked(app,false);break;}
#ifdef DOTDOCK_OWNER_GATEWAY_SELECTION
  OriginCommand selected{};
  if(originQueue&&xQueueReceive(originQueue,&selected,0)==pdTRUE){
   const std::string_view proposed(selected.origin.data());
   // UI confirmation is not sufficient: storage absence and idle enrollment
   // are rechecked on the sole runtime owning worker, before durable commit.
   const bool saved=!unlinkRequested.load()&&!unlinking&&runtime.canChangeOrigin()&&originStore.select(proposed);
   app.ui()->run_blocking([&app,saved]{if(auto* h=panel(app))h->dotdock_panel().set_durable_site_save_result(saved);});
   if(saved){ota_interrupt_check();nativeReady.store(false);app.flush_storage();vTaskDelay(pdMS_TO_TICKS(900));esp_restart();}
  }
#endif
  // Pending unlink is persisted before the network call. Drain and wipe
  // any captured microphone buffer. Never fetch/send normal account data.
  if(unlinking||runtime.unlinkPending()||runtime.unlinkWriteFailed()){
   nativeReady.store(false);unsigned held=1;captureState.compare_exchange_strong(held,3);
   CapturePacket* p=nullptr;if(captureResults&&xQueueReceive(captureResults,&p,0)==pdTRUE&&p){if(p->data.ok())ddmail::wipe(p->data.span());delete p;captureInFlight.store(false);}
   if(runtime.unlinkPending()&&trustedNow(app)){
    std::string unused;runtime.tick(unused);for(volatile char& ch:unused)ch=0;
    if(!runtime.unlinkPending()){unlinking=false;seen=runtime.enrollmentStep();linked(app,false);unlinkUi(app,Home::UnlinkUi::None);}
   }
   vTaskDelay(pdMS_TO_TICKS(250));continue;
  }
  apps.sync(runtime,trustedNow(app));apps.service(runtime,trustedNow(app));
  const bool otaIdle=!unlinkRequested.load()&&!runtime.unlinkPending()&&!runtime.unlinkWriteFailed()&&!runtime.waitingVoice()&&
      (!runtime.nativeAudioEnabled()||!captureInFlight.load())&&
      (seen==ddprod::EnrollmentStep::Idle||seen==ddprod::EnrollmentStep::Active||seen==ddprod::EnrollmentStep::Failed);
  if(!otaIdle)ota_interrupt_check();
  ota_tick(app,otaIdle);
  if(ota_pending()&&otaIdle){
   // Prevent new native capture before running the exclusive outbound
   // update. A race with a pressed Talk button defers the update.
   bool idle=false;
   {std::lock_guard lock(gestureGate);nativeReady.store(false);idle=!captureInFlight.load();}
   if(idle){ota_service(app);continue;}
  }

  if(!trustedNow(app)){
   if(idleSnapshotActive){
    app.ui()->run_blocking([&]{if(auto* h=panel(app))h->dotdock_panel().clear_idle_snapshot();});idleSnapshotActive=false;
   }
   nativeReady.store(false);unsigned held=1;captureState.compare_exchange_strong(held,3);
   CapturePacket* p=nullptr;if(captureResults&&xQueueReceive(captureResults,&p,0)==pdTRUE&&p){if(p->data.ok())ddmail::wipe(p->data.span());delete p;captureInFlight.store(false);}
   vTaskDelay(pdMS_TO_TICKS(250));continue;}
  if(runtime.nativeAudioEnabled()){
#ifdef DOTDOCK_VOICE_PREWAKE
   if(captureInFlight.load()&&!intentAttempted){
    intentAttempted=true;
    if(!captureCancelled.load()&&!unlinkRequested.load())(void)runtime.beginNativeIntent();
   }
#endif
   CapturePacket* p=nullptr;
   if(captureResults&&xQueueReceive(captureResults,&p,0)==pdTRUE&&p){
    nativeReady.store(false);captureInFlight.store(false);
    auto data=std::move(p->data);delete p;painted=rendered=loaded=false;pending.clear();nextPlayback=nextFrame=answerDeadline=0;
    if(data.ok()&&!unlinkRequested.load()&&!captureCancelled.load()){const bool sent=runtime.submitNativeAudio(data.span(),[]{return voiceCancelRequested.load()||unlinkRequested.load();});ddmail::wipe(data.span());if(!voiceCancelRequested.load())voice(app,sent?Voice::WaitingNative:Voice::Unavailable);}
    else {if(data.ok())ddmail::wipe(data.span());if(!voiceCancelRequested.load()){runtime.cancelNativeIntent();voice(app,Voice::Unavailable);}}
#ifdef DOTDOCK_VOICE_PREWAKE
    intentAttempted=false;
#endif
   }
#ifdef DOTDOCK_VOICE_PREWAKE
   if(captureInFlight.load()){vTaskDelay(pdMS_TO_TICKS(25));continue;}
   // Capture task failure/queue failure may clear in-flight without a packet.
   if(intentAttempted){if(!voiceCancelRequested.load())runtime.cancelNativeIntent();intentAttempted=false;}
#endif
   if(voiceCancelRequested.exchange(false)){
    const bool hadView=loaded;
    const bool cancelled=runtime.cancelNativeIntent();for(volatile char& ch:pending)ch=0;pending.clear();painted=rendered=loaded=false;nextPlayback=nextFrame=answerDeadline=0;
    if(hadView){replyAudio(app,ReplyAudio::Skipped,loadedRequest);}
    loadedRequest.clear();
    voice(app,(hadView||cancelled)?Voice::Idle:Voice::Unavailable);continue;
   }
   nativeReady.store(captureTask&&!captureInFlight.load()&&runtime.isLinked()&&!runtime.waitingVoice()&&runtime.nativeVoiceAvailable()&&app.registry().get<wisp::hal::AudioIn>("audio_in.main")&&app.registry().get<wisp::hal::AudioOut>("audio_out.main"));
  }
  if(!runtime.nativeAudioEnabled()&&!pending.empty()&&runtime.waitingVoice()&&render(app,runtime,pending,true)){
   rendered=runtime.renderedVoice();if(rendered){for(volatile char& ch:pending)ch=0;pending.clear();}
  }
  const bool before=runtime.waitingVoice();const auto previousVoiceStage=runtime.voicePollStage();std::string view;const bool got=runtime.tick(view);const auto step=runtime.enrollmentStep();
  if(runtime.nativeAudioEnabled()&&runtime.waitingVoice()&&runtime.voicePollStage()!=previousVoiceStage&&!unlinkRequested.load())voiceStage(app,runtime.voicePollStage());
  if(runtime.takeStatusDenied())(void)app.ui()->post([&app]{if(auto* h=panel(app))h->dotdock_panel().set_status_link(false);});
  if(step!=seen){
   if(step==ddprod::EnrollmentStep::Compare)update(app,generation,Ui::Compare,std::string(runtime.compareCode()));
   else if(step==ddprod::EnrollmentStep::Active){linked(app,true);update(app,generation,Ui::Active);}
   else if(step==ddprod::EnrollmentStep::Failed)update(app,generation,Ui::Failed);
   seen=step;
  }
  if(!before&&runtime.waitingVoice()){loadedRequest.clear();rendered=painted=loaded=false;nextPlayback=nextFrame=answerDeadline=0;voice(app,runtime.nativeAudioEnabled()?Voice::WaitingNative:Voice::WaitingPhone);}
  if(before&&!runtime.waitingVoice()){
   if(runtime.nativeAudioEnabled()&&loaded){replyAudio(app,ReplyAudio::Unavailable,loadedRequest);voice(app,Voice::Idle);}
   else voice(app,rendered?Voice::Idle:runtime.takeVoiceFailed()?Voice::RelayFailed:Voice::TimedOut);
   painted=rendered=loaded=false;nextPlayback=nextFrame=answerDeadline=0;for(volatile char& ch:pending)ch=0;pending.clear();
  }
  if(unlinkRequested.load()||voiceCancelRequested.load()){for(volatile char& ch:view)ch=0;view.clear();continue;}
  if(got){
   if(runtime.waitingVoice()){
    pending=std::move(view);
    if(runtime.nativeAudioEnabled()){
     const auto now=trustedNow(app);
     answerDeadline=std::min(runtime.voiceReplyExpiry(),now?now+30000:runtime.voiceReplyExpiry());
    }else if(render(app,runtime,pending,true)){
     rendered=runtime.renderedVoice();if(rendered){for(volatile char& ch:pending)ch=0;pending.clear();}
    }
   }else{(void)render(app,runtime,view,false);for(volatile char& ch:view)ch=0;}
  }
  if(runtime.nativeAudioEnabled()&&runtime.waitingVoice()&&answerDeadline){
   const auto now=trustedNow(app);
   if(now&&now>=answerDeadline){
    const bool hadView=loaded;(void)runtime.cancelNativeIntent();for(volatile char& ch:pending)ch=0;pending.clear();
    if(hadView){replyAudio(app,ReplyAudio::Unavailable,loadedRequest);voice(app,Voice::Idle);}else voice(app,Voice::TimedOut);
    painted=rendered=loaded=false;nextPlayback=nextFrame=answerDeadline=0;continue;
   }
   if(now&&now>=nextFrame&&!painted){
    nextFrame=now+500;
    if(!loaded&&!pending.empty()){
     loaded=loadNativeVoice(app,runtime,pending,painted);
     if(loaded){loadedRequest=runtime.voiceRequestId();for(volatile char& ch:pending)ch=0;pending.clear();}
    }else if(loaded)painted=verifyNativeVoice(app,runtime);
   }
   if(painted&&!rendered)rendered=runtime.renderedVoice();
   if(runtime.viewAcked()&&now&&now>=nextPlayback&&!voiceCancelRequested.load()){
    nextPlayback=now+2000;std::vector<uint8_t> raw;
    const auto audio=runtime.fetchNativePlayback(raw);
    if(audio==ddprod::NativeRuntime::NativePlaybackResult::Ready){
     if(!unlinkRequested.load()&&!voiceCancelRequested.load()&&trustedNow(app)<answerDeadline&&trustedNow(app)!=0){
      replyAudio(app,ReplyAudio::Playing,loadedRequest);
      const bool played=play(app,raw,runtime.voiceReplyExpiry());
      if(!voiceCancelRequested.load()){
       if(played){runtime.finishNativeAudio();replyAudio(app,ReplyAudio::Complete,loadedRequest);}
       else{(void)runtime.cancelNativeIntent();replyAudio(app,ReplyAudio::Unavailable,loadedRequest);}
       voice(app,Voice::Idle);painted=rendered=loaded=false;nextPlayback=nextFrame=answerDeadline=0;
      }
     }else{
      ddmail::wipe(raw);
      if(!unlinkRequested.load()&&!voiceCancelRequested.load()){
       (void)runtime.cancelNativeIntent();replyAudio(app,ReplyAudio::Unavailable,loadedRequest);voice(app,Voice::Idle);
       painted=rendered=loaded=false;nextPlayback=nextFrame=answerDeadline=0;
      }
     }
    }else if(audio==ddprod::NativeRuntime::NativePlaybackResult::Unavailable&&!voiceCancelRequested.load()){
     (void)runtime.cancelNativeIntent();replyAudio(app,ReplyAudio::Unavailable,loadedRequest);voice(app,Voice::Idle);
     painted=rendered=loaded=false;nextPlayback=nextFrame=answerDeadline=0;
    }
   }
  }
  // No model wake or per-frame reads. Probe the actual local preference
  // only at a due slot, after ordinary status and active voice handling.
  const auto idleMono=uint64_t(esp_timer_get_time()/1000);
  if(idleMono>=nextIdlePrefs&&runtime.idleReadDue(idleMono)&&!captureInFlight.load()&&!unlinkRequested.load()&&!voiceCancelRequested.load()){
   nextIdlePrefs=idleMono+5000;
   unsigned categories=0;
   app.ui()->run_blocking([&]{if(auto* h=panel(app))categories=h->dotdock_panel().idle_feed_categories();});
   if(categories&&!captureInFlight.load()&&!unlinkRequested.load()&&!voiceCancelRequested.load()){
    ddprod::IdleSnapshot snapshot;
    const auto result=runtime.pollIdle(idleMono,categories,snapshot,[]{return captureInFlight.load()||unlinkRequested.load()||voiceCancelRequested.load();});
    using R=ddprod::IdleReadStatus;
    if(result==R::Accepted){
     bool applied=false;
     app.ui()->run_blocking([&]{
      const auto now=trustedNow(app);
      if(auto* h=panel(app)){
       if(runtime.isLinked()&&securePanelReady()&&!unlinkRequested.load()&&now>=snapshot.issued&&now<snapshot.expires&&h->dotdock_panel().idle_feed_categories())
        applied=h->dotdock_panel().apply_idle_snapshot(snapshot.plaintext,snapshot.issued,snapshot.expires,now);
       else h->dotdock_panel().clear_idle_snapshot();
      }
     });idleSnapshotActive=applied;
    }else if(result==R::Empty||result==R::Denied||result==R::Invalid){
     app.ui()->run_blocking([&]{if(auto* h=panel(app))h->dotdock_panel().clear_idle_snapshot();});idleSnapshotActive=false;
    }
    // A transient network error never extends the original absolute expiry.
   }
  }
  vTaskDelay(pdMS_TO_TICKS(runtime.nativeAudioEnabled()?25:150));
 }
 nvs_close(nvs);vTaskDelete(nullptr);
}
}
void start_durable(wisp::app::App& app){
 if(!app.ui()||!app.shell())return;
#ifdef DOTDOCK_OWNER_GATEWAY_SELECTION
 if(std::string_view(Origin).size()&&!ddprod::ownerGatewayOrigin(Origin))return;
#else
 if(!ddprod::siteOrigin(Origin))return;
#endif
 if(!securePanelReady()){printf("DotDock secure boot/root/storage not commissioned; private link unavailable\n");return;}
 queue=xQueueCreate(6,sizeof(Command));if(!queue)return;
 appsQueue=xQueueCreate(1,sizeof(AppsCommand*));if(!appsQueue){vQueueDelete(queue);queue=nullptr;return;}
#ifdef DOTDOCK_OWNER_GATEWAY_SELECTION
 originQueue=xQueueCreate(1,sizeof(OriginCommand));if(!originQueue){vQueueDelete(queue);queue=nullptr;vQueueDelete(appsQueue);appsQueue=nullptr;return;}
#endif
 if(xTaskCreate(run,"dd_durable",16384,&app,4,nullptr)!=pdPASS){vQueueDelete(queue);queue=nullptr;vQueueDelete(appsQueue);appsQueue=nullptr;
#ifdef DOTDOCK_OWNER_GATEWAY_SELECTION
  vQueueDelete(originQueue);originQueue=nullptr;
#endif
 }
}
}
