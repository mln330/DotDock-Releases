// Physical touchscreen commissioning only. No account binding, persistent keys,
// inbound HTTP, background microphone, or model invocation. The UI owns intent;
// the dedicated worker owns the crypto/network state. Stale generations cannot
// publish UI or authorize a sample.
#include "appliance_pairing_qa.hpp"
#include "native-pairing-client.hpp"
#include <atomic>
#include <sys/time.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "wisp/app/app.hpp"
#include "wisp/shell/home.hpp"
#include "wisp/shell/shell.hpp"
#include "wisp/ui/ui_runtime.hpp"
namespace ddappliance {
namespace {
using Home=wisp::shell::DotDockHome;
using Action=Home::PairAction;
using Ui=Home::PairUi;
struct Command{Action action;unsigned generation;};
QueueHandle_t queue=nullptr;
std::atomic<unsigned> current{0};
constexpr auto Origin=DOTDOCK_PAIRING_QA_ORIGIN;
uint64_t utc_ms(){timeval t{};if(gettimeofday(&t,nullptr)!=0||t.tv_sec<1704067200)return 0;return uint64_t(t.tv_sec)*1000+uint64_t(t.tv_usec)/1000;}
uint64_t mono_ms(){return uint64_t(esp_timer_get_time())/1000;}
bool alive(unsigned generation){return generation&&current.load(std::memory_order_acquire)==generation;}
wisp::shell::Home* home(wisp::app::App& app){auto* sh=app.shell();return sh?sh->home():nullptr;}
void update(wisp::app::App& app,unsigned g,Ui s,std::string public_payload={}){
 if(!alive(g))return;
 (void)app.ui()->post([&app,g,s,p=std::move(public_payload)]{if(alive(g))if(auto* h=home(app))h->update_dotdock_pairing_qa(g,s,p);});
}
void render(wisp::app::App& app,unsigned g,std::string public_view){
 if(!alive(g))return;
 (void)app.ui()->post([&app,g,v=std::move(public_view)]{if(alive(g))if(auto* h=home(app))if(!h->show_dotdock_pairing_qa(g,v))h->update_dotdock_pairing_qa(g,Ui::Failed,{});});
}
void run(void* context){
 auto& app=*static_cast<wisp::app::App*>(context);
 ddmail::PairingClient client;unsigned g=0;bool requesting=false;uint64_t active_deadline=0,request_deadline=0,next_read=0;
 auto clear=[&]{client.cancel();g=0;requesting=false;active_deadline=request_deadline=next_read=0;};
 for(;;){
  Command c;
  if(xQueueReceive(queue,&c,pdMS_TO_TICKS(100))==pdTRUE){
   if(c.action==Action::Cancel){if(c.generation==g)clear();continue;}
   if(!alive(c.generation))continue;
   if(c.action==Action::Begin){clear();g=c.generation;auto time=utc_ms();if(!time||!client.begin(Origin,time)){update(app,g,Ui::Failed);clear();continue;}update(app,g,Ui::Offer,client.public_offer_json());}
   else if(c.generation==g&&c.action==Action::CompareConfirmed&&client.step()==ddmail::PairStep::Compare){
    if(!client.accept_code(client.compare_code(),utc_ms())){update(app,g,Ui::Failed);clear();}
   }else if(c.generation==g&&c.action==Action::Sample&&client.step()==ddmail::PairStep::Active&&!requesting){
    std::string box,id;auto time=utc_ms();if(!time||!client.request_sample(1,time,box,id)){update(app,g,Ui::Failed);clear();continue;}
    requesting=true;request_deadline=mono_ms()+55000;next_read=mono_ms()+2000;
   }
  }
  if(!g)continue;
  if(!alive(g)){clear();continue;}
  auto now=utc_ms();const auto monotonic=mono_ms();if(!now||(active_deadline&&monotonic>=active_deadline)){update(app,g,Ui::Failed);clear();continue;}
  const auto before=client.step(),after=client.poll(now);
  if(!alive(g)){clear();continue;}
  if(before!=after){if(after==ddmail::PairStep::Compare)update(app,g,Ui::Compare,std::string(client.compare_code()));else if(after==ddmail::PairStep::Active){active_deadline=mono_ms()+120000;update(app,g,Ui::Active);}else if(after==ddmail::PairStep::Failed){update(app,g,Ui::Failed);clear();continue;}}
  if(requesting&&monotonic>=next_read){
    if(monotonic>=request_deadline){update(app,g,Ui::Failed);clear();continue;}
    next_read=monotonic+2000;std::string view,id;uint64_t sequence=0;
    if(client.fetch_sample(now,view,sequence,id)){if(alive(g))render(app,g,std::move(view));clear();}
  }
 }
}
}
void start(wisp::app::App& app){
 if(!app.ui()||!app.shell()||!ddmail::synthetic_site_origin(Origin))return;
 queue=xQueueCreate(6,sizeof(Command));if(!queue)return;
 if(xTaskCreate(run,"dd_pair_qa",12288,&app,4,nullptr)!=pdPASS){vQueueDelete(queue);queue=nullptr;return;}
 (void)app.ui()->post([&app]{if(auto* h=home(app))h->set_dotdock_pairing_qa([&app](Action a,unsigned g){
  if(a==Action::Begin)current.store(g,std::memory_order_release);
  if(a==Action::Cancel){if(alive(g))current.store(0,std::memory_order_release);}
  Command cmd{a,g};if(xQueueSend(queue,&cmd,0)!=pdTRUE&&a!=Action::Cancel){if(auto* h=home(app))h->update_dotdock_pairing_qa(g,Ui::Failed,{});current.store(0,std::memory_order_release);}
 },Origin);});
}
}
