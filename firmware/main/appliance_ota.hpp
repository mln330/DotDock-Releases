#pragma once

#include <string>
namespace wisp::app { class App; }
namespace ddappliance {
enum class OtaState { Unconfigured, Idle, Checking, Available, Current, Downloading, Verifying, Restarting, Failed };
struct OtaSnapshot {
    OtaState state = OtaState::Unconfigured;
    std::string version;
    std::string message;
    unsigned percent = 0;
    bool can_install = false;
    bool configured = false;
    bool checking = false, auto_enabled = false, auto_saving = false, banner = false, pref_error = false;
};
// Manifest checks happen in a dedicated low-priority task; install remains
// exclusive on the durable worker. No network/flash on the UI thread.
void ota_tick(wisp::app::App& app,bool idle);
void ota_interrupt_check();
bool ota_set_auto(bool enabled);
void ota_init(wisp::app::App& app);
bool ota_pending();
void ota_service(wisp::app::App& app);
OtaSnapshot ota_snapshot();
// Native UI only; false=check; true=explicit install after showing Available.
bool ota_request(bool install);
// Native UI cancellation for an available/installing request. A download
// can be cancelled before boot-selection; an already selected restart can't.
bool ota_cancel();
}
