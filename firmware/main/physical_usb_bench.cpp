// Opt-in offline physical panel commissioning. Sole native USB reader; no
// network, pairing, audio or model transport; no credentials or flash writes.
#include "physical_usb_bench.hpp"
#include "../headless/main/usb_bench.hpp"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <span>
#include "driver/usb_serial_jtag.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "psa/crypto.h"
#include "wisp/app/app.hpp"
#include "wisp/os/os.hpp"
#include "wisp/shell/home.hpp"
#include "wisp/shell/shell.hpp"
#include "wisp/ui/ui_runtime.hpp"
namespace ddphysical {
namespace {
constexpr size_t Pixels=320*480;
constexpr std::string_view Neutral=R"json({"version":1,"view_id":"sample-cleared","title":"SAMPLE: cleared","nodes":[{"type":"text","text":"USB bench view cleared."}]})json";
constexpr uint64_t RenderMs=5000;
struct Memory {
    size_t internal_free=0,internal_largest=0,psram_free=0,psram_largest=0;
};
Memory memory_now() {
    constexpr uint32_t Internal=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    return {heap_caps_get_free_size(Internal), heap_caps_get_largest_free_block(Internal),
            heap_caps_get_free_size(MALLOC_CAP_SPIRAM),heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)};
}
struct Job {
    ddusb::Frame frame;
    std::atomic<bool> done{true}, cancelled{false};
    uint64_t deadline=0;
    bool accepted=false;
    Memory before{},after{};
    uint64_t render_us=0;
    std::string image_digest;
};
Job job;
std::string current_id; // UI thread only
bool expired(const Job& j) { return j.cancelled.load() || wisp::os::now_ms()>=j.deadline; }
std::string sha(std::span<const uint8_t> data) {
    unsigned char bytes[32]; size_t n=0;
    if(psa_crypto_init()!=PSA_SUCCESS||psa_hash_compute(PSA_ALG_SHA_256,data.data(),data.size(),bytes,sizeof bytes,&n)!=PSA_SUCCESS||n!=sizeof bytes) return {};
    constexpr char h[]="0123456789abcdef"; std::string out; out.reserve(64);
    for(auto v:bytes) {out.push_back(h[v>>4]);out.push_back(h[v&15]);} return out;
}
std::string sha(std::string_view data) {
    return sha(std::span(reinterpret_cast<const uint8_t*>(data.data()),data.size()));
}
void out(const std::string& s) {
    // Use stdio with the installed native VFS driver, not the UART, and
    // send an entire receipt line at once. Ignore incidental Wisp log lines.
    std::printf("%s\n",s.c_str()); std::fflush(stdout);
}
wisp::shell::Home* active_home(wisp::app::App& app) {
    auto* sh=app.shell();auto* ui=app.ui();
    if(!ui||!sh||ui->paused()||sh->sliding()||sh->page()!=wisp::shell::Page::Home||
       !sh->home()||sh->shape().width!=320||sh->shape().height!=480||
       lv_screen_active()!=sh->home_screen()||lv_obj_get_child_count(lv_layer_top())!=0) return nullptr;
    return sh->home();
}
void clear(wisp::shell::Home& home) {
    (void)home.show_usb_bench_view(Neutral); current_id.clear();
}
void apply(wisp::app::App& app) {
    if(job.frame.kind==ddusb::Kind::Cancel) {
        // Clear the exact current data even if user has navigated away.
        auto* shell=app.shell();
        if(shell&&shell->home()&&!expired(job)&&current_id==job.frame.id) {
            clear(*shell->home());job.accepted=true;
        }
    } else if(auto* home=active_home(app);home&&!expired(job)) {
        const auto began=esp_timer_get_time();
        job.before=memory_now();
        if(wisp::shell::dotdock::validate_scene(job.frame.payload)) {
            // Snapshot buffers can exceed half a MiB. Refuse if the PSRAM
            // heap is fragmented/insufficient instead of relying on internal RAM.
            if(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)>=Pixels*4+65536&&
               heap_caps_get_free_size(MALLOC_CAP_SPIRAM)>=Pixels*10+131072&&
               !expired(job)&&home->show_usb_bench_view(job.frame.payload)) {
                current_id=job.frame.id;
                lv_obj_invalidate(lv_screen_active());
                lv_refr_now(lv_display_get_default());
                // Snapshot is native LVGL RGB888, not a panel readback.
                auto rgb=app.ui()->snapshot_rgb888();
                if(rgb&&rgb.value().size()==Pixels*3) job.image_digest=sha(std::span<const uint8_t>(rgb.value()));
                job.accepted=!expired(job)&&ddusb::hex(job.image_digest,64);
                if(!job.accepted) clear(*home);
            }
        }
        job.after=memory_now(); // RGB snapshot allocation has been destroyed.
        job.render_us=static_cast<uint64_t>(esp_timer_get_time()-began);
    }
    job.done.store(true,std::memory_order_release);
}
void erase_job() {
    std::fill(job.frame.payload.begin(),job.frame.payload.end(),'\0');
    job.frame={};job.image_digest.clear();
}
void run(void* context) {
    auto& app=*static_cast<wisp::app::App*>(context);
    ddusb::Parser parser;ddusb::Seen seen;
    out("DDUSB1 READY NATIVE_USB OFFLINE_PANEL");
    for(;;) {
        uint8_t buf[128];
        int n=usb_serial_jtag_read_bytes(buf,sizeof buf,pdMS_TO_TICKS(100));
        for(int i=0;i<std::max(n,1);++i) {
            auto f=n>0?parser.feed(buf[i],wisp::os::now_ms()):parser.tick(wisp::os::now_ms());
            if(f.kind==ddusb::Kind::None)continue;
            if(f.kind==ddusb::Kind::Error){out("DDUSB1 ERROR FRAME");continue;}
            if(f.kind==ddusb::Kind::View) {
                if(sha(f.payload)!=f.digest){out("DDUSB1 ERROR DIGEST");continue;}
                if(!seen.reserve(f.id)){out("DDUSB1 ERROR REPLAY_OR_CAPACITY");continue;}
            }
            job.frame=std::move(f);job.image_digest.clear();job.accepted=false;
            job.before={};job.after={};job.render_us=0;
            job.deadline=wisp::os::now_ms()+RenderMs;
            job.cancelled.store(false);job.done.store(false);
            if(!app.ui()->post([&app]{apply(app);})) {
                job.done.store(true);erase_job();out("DDUSB1 ERROR QUEUE");continue;
            }
            bool timed=false;
            while(!job.done.load(std::memory_order_acquire)) {
                if(!timed&&wisp::os::now_ms()>=job.deadline) {
                    timed=true;job.cancelled.store(true);out("DDUSB1 ERROR RENDER_TIMEOUT");
                }
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            // No late ACK, even if the UI finished while the worker was asleep.
            if(!timed&&wisp::os::now_ms()<job.deadline) {
                if(job.accepted&&job.frame.kind==ddusb::Kind::Cancel)out("DDUSB1 CANCELLED "+job.frame.id);
                else if(job.accepted) {
                    // Report bounded aggregate timing/heap, tied to the exact
                    // request and digest. No contents, account or task names.
                    const auto& b=job.before;const auto& a=job.after;
                    out("DDUSB1 METRICS "+job.frame.id+" "+job.frame.digest+" "+
                        std::to_string(job.render_us)+" "+
                        std::to_string(b.internal_free)+" "+std::to_string(b.internal_largest)+" "+
                        std::to_string(a.internal_free)+" "+std::to_string(a.internal_largest)+" "+
                        std::to_string(b.psram_free)+" "+std::to_string(b.psram_largest)+" "+
                        std::to_string(a.psram_free)+" "+std::to_string(a.psram_largest));
                    if(wisp::os::now_ms()<job.deadline)
                        out("DDUSB1 ACK "+job.frame.id+" "+job.frame.digest+" NATIVE_SNAPSHOT 153600 "+job.image_digest);
                    else {
                        out("DDUSB1 ERROR RENDER_TIMEOUT");
                        auto id=job.frame.id;
                        (void)app.ui()->post([&app,id=std::move(id)] {
                            auto* sh=app.shell();
                            if(sh&&sh->home()&&current_id==id)clear(*sh->home());
                        });
                    }
                }
                else out("DDUSB1 ERROR RENDER");
            } else {
                if(!timed)out("DDUSB1 ERROR RENDER_TIMEOUT");
                // Clear exact stale view if the final deadline edge passed
                // between the UI completion and the worker observing it.
                if(job.accepted&&job.frame.kind==ddusb::Kind::View) {
                    auto id=job.frame.id;
                    (void)app.ui()->post([&app,id=std::move(id)] {
                        auto* sh=app.shell();
                        if(sh&&sh->home()&&current_id==id)clear(*sh->home());
                    });
                }
            }
            erase_job();
        }
    }
}
}
void start(wisp::app::App& app) {
    if(!app.ui()||!app.shell()||!usb_serial_jtag_is_driver_installed()||
       xTaskCreate(run,"dd_usb_panel",6144,&app,3,nullptr)!=pdPASS)out("DDUSB1 ERROR START");
}
}
