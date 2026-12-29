#pragma once
#include <string>

#include "lvgl.h"
#include "wisp/hal/display_geometry.hpp"
#include "wisp/shell/dotdock.hpp"
#include "wisp/shell/dotdock_scene.hpp"
namespace wisp::shell {
// UI-thread owned appliance shell. Identity is presentation, never account authority.
class DotDockHome {
public:
    void start(lv_obj_t* parent, const hal::ScreenShape& shape);
    void refresh();
    // Caller must establish owner authorization before supplying a real view.
    Result<void> show_view(std::string_view spec);
    void set_identity(std::string name, uint32_t accent = 0x73BDB1);

private:
    enum class Page { Home, Apps, Updates, Settings, Cost, Timer, Details, Generated };
    static void clicked(lv_event_t* event);
    void action(unsigned id);
    void render();
    void begin_sample();
    dotdock::Session session_;
    dotdock::SceneView generated_;
    lv_obj_t *root_ = nullptr, *content_ = nullptr, *clock_ = nullptr, *date_ = nullptr,
             *halo_ = nullptr, *eye_left_ = nullptr, *eye_right_ = nullptr;
    lv_obj_t* nav_[4]{};
    std::string name_ = "Dot", shown_key_, note_;
    uint32_t accent_ = 0x73BDB1;
    Page page_ = Page::Home;
    unsigned sequence_ = 0, profile_ = 0, grams_ = 235;
    uint64_t listening_until_ = 0, timer_until_ = 0;
    int64_t queued_at_ = 0;
    int width_ = 320;
};
}  // namespace wisp::shell
