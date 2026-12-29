#pragma once
#include <array>
#include <map>
#include <string>

#include "lvgl.h"
#include "wisp/base/result.hpp"
#include "wisp/base/value.hpp"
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
    }
    bool toggle(std::string_view target);
    bool checked(std::string_view target) const;
    std::string title() const;

private:
    static void clicked(lv_event_t* e);
    void node(lv_obj_t* parent, const Value& spec, bool half = false);
    struct Binding {
        SceneView* owner = nullptr;
        std::string target;
    };
    Value spec_;
    std::array<Binding, 32> bindings_{};
    unsigned binding_count_ = 0;
    std::map<std::string, bool> checked_;
    std::map<std::string, lv_obj_t*> labels_, details_;
};
}  // namespace wisp::shell::dotdock
