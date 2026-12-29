#pragma once
#include <array>
#include <map>
#include <string>

#include "lvgl.h"
#include "wisp/base/result.hpp"
#include "wisp/base/value.hpp"
#include "wisp/shell/dotdock_calc.hpp"
namespace wisp::shell::dotdock {
// Declarative Scene v1. Data and local presentation only: no host/device capabilities.
Result<Value> validate_scene(std::string_view json);
class SceneView {
public:
    Result<void> load(std::string_view json);
    void render(lv_obj_t* parent);
    void detach() {
        labels_.clear();
        details_.clear();
        calc_labels_.clear();
        calc_buttons_.clear();
    }
    bool toggle(std::string_view target);
    bool checked(std::string_view target) const;
    std::string title() const;
    std::string view_id() const;

private:
    static void clicked(lv_event_t* e);
    static void calc_clicked(lv_event_t* e);
    void calc_render(lv_obj_t* parent);
    void calc_refresh();
    void node(lv_obj_t* parent, const Value& spec, bool half = false);
    struct Binding {
        SceneView* owner = nullptr;
        std::string target;
    };
    struct CalcBinding {SceneView* owner=nullptr;std::string key;int direction=0;};
    struct CalcButtons {lv_obj_t* minus=nullptr;lv_obj_t* plus=nullptr;};
    CalcModel calc_;
    std::array<CalcBinding,8> calc_bindings_{};
    unsigned calc_binding_count_=0;
    std::map<std::string,lv_obj_t*> calc_labels_;
    std::map<std::string,CalcButtons> calc_buttons_;
    Value spec_;
    std::string view_id_;
    std::array<Binding, 32> bindings_{};
    unsigned binding_count_ = 0;
    std::map<std::string, bool> checked_;
    std::map<std::string, lv_obj_t*> labels_, details_;
};
}  // namespace wisp::shell::dotdock
