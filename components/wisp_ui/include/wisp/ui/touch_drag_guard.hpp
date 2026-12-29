#pragma once

#include <cstdint>
#include "lvgl.h"

namespace wisp::ui {
// DotDock's physical contact boundary. LVGL's active widget/scroll object can
// disappear during a redraw; it is not reliable evidence that a held finger
// is a new tap. Keep the physical gesture independent of all widget pointers.
class TouchDragGuard {
public:
    static constexpr int32_t slop_px = 8;

    // Run once per real controller sample, before LVGL processes its point.
    // read_ok distinguishes a real empty touch sample from an I2C/read error.
    void sample(lv_indev_t* indev, const lv_indev_data_t& data, bool read_ok) {
        const bool pressed = data.state == LV_INDEV_STATE_PRESSED;
        const bool scrolling = lv_indev_get_scroll_obj(indev) != nullptr;
        if (!read_ok) {
            // Never turn an uncertain sensor read into a tap. If contact
            // resumes, it stays cancelled until an actual good empty sample.
            cancelled_ = true;
            uncertain_ = true;
            if (down_) lv_indev_wait_release(indev);
            return;
        }
        if (pressed) {
            if (!down_) {
                down_ = true;
                cancelled_ = uncertain_;
                start_ = data.point;
            } else if (!cancelled_) {
                const int64_t dx = int64_t(data.point.x) - start_.x;
                const int64_t dy = int64_t(data.point.y) - start_.y;
                // Direction independent, relative to the initial contact
                // rather than per-read displacement. Returning to the start
                // must not restore a click. Native scroll also takes the tap.
                if (scrolling || dx >= slop_px || dx <= -slop_px || dy >= slop_px || dy <= -slop_px ||
                    dx*dx + dy*dy >= int64_t(slop_px)*slop_px) cancelled_ = true;
            }
            return;
        }
        if (down_ && scrolling) cancelled_ = true;
        if (cancelled_ && (down_ || uncertain_)) {
            // On the release sample only: LVGL's own wait-release path
            // delivers PRESS_LOST, clears the pressed target, suppresses
            // RELEASED/SHORT_CLICKED/CLICKED, and finishes native scrolling.
            // Setting it during a drag would incorrectly stop list motion.
            lv_indev_wait_release(indev);
        }
        down_ = false;
        uncertain_ = false;
        // Keep cancellation latched across release dispatch, even if a
        // background render resets LVGL. Only the next real down resets it.
    }

    void install(lv_indev_t* indev) {
        lv_indev_add_event_cb(indev, &TouchDragGuard::event, LV_EVENT_ALL, this);
    }

    bool cancelled() const { return cancelled_; }

private:
    static void event(lv_event_t* e) {
        auto* self = static_cast<TouchDragGuard*>(lv_event_get_user_data(e));
        auto* indev = static_cast<lv_indev_t*>(lv_event_get_target(e));
        if (!self || !indev) return;
        const auto code = lv_event_get_code(e);
        auto* target = static_cast<lv_obj_t*>(lv_event_get_param(e));
        if (code == LV_EVENT_PRESSED && !self->cancelled_) {
#if LV_USE_BUTTONMATRIX
            // Keyboard/button-matrix keys that normally commit on DOWN
            // (e.g. space/backspace) must wait until an intentional release.
            // Refresh the control flag on each press because mode changes
            // replace the keyboard map. Repeat flags/legitimate holds stay.
            if (target && lv_obj_has_class(target, &lv_buttonmatrix_class))
                lv_buttonmatrix_set_button_ctrl_all(target, LV_BUTTONMATRIX_CTRL_CLICK_TRIG);
#endif
            return;
        }
        if (!self->cancelled_) return;
        // A redraw/retarget can emit a fresh PRESSED or long-press event
        // while the same physical contact is already a drag. Do not allow
        // those actions; PRESSING and scroll events still go through.
        if (code == LV_EVENT_PRESSED || code == LV_EVENT_LONG_PRESSED ||
            code == LV_EVENT_LONG_PRESSED_REPEAT || code == LV_EVENT_SHORT_CLICKED ||
            code == LV_EVENT_CLICKED) lv_indev_stop_processing(indev);
    }

    lv_point_t start_{};
    bool down_ = false;
    bool cancelled_ = false;
    bool uncertain_ = false;
};
} // namespace wisp::ui
