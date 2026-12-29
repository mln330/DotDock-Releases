#pragma once
#include <string>
#include <vector>

#include "lvgl.h"
#include "wisp/hal/display_geometry.hpp"
#include "wisp/shell/dotdock.hpp"
#include "wisp/shell/dotdock_scene.hpp"
#include "wisp/shell/dotdock_usage_glance.hpp"
namespace wisp::shell {
// UI-thread owned appliance shell. Identity is presentation, never account authority.
class DotDockHome {
public:
    void start(lv_obj_t* parent, const hal::ScreenShape& shape);
    void refresh();
    // Caller must establish owner authorization before supplying a real view.
    Result<void> show_view(std::string_view spec);
    void set_identity(std::string name, uint32_t accent = 0x73BDB1);
    // Data-only snapshot; the calling transport must authenticate the owner. No request/action is made here.
    struct WorkEntry { std::string title, detail; bool blocked = false; };
    bool set_work_snapshot(std::vector<WorkEntry> entries, bool synthetic);
    void clear_work_snapshot();
    struct DailyReport { std::string title, summary, detail; };
    bool set_daily_reports(std::vector<DailyReport> entries, bool synthetic);
    void clear_daily_reports();
    // Snapshot only. Due/urgency are supplied by the authenticated owner feed, never inferred from title.
    struct Reminder { std::string title, when; unsigned urgency = 0; }; // 0 later, 1 today, 2 imminent/due.
    struct ActionItem { std::string title, detail; bool due = false; };
    bool set_attention_snapshot(std::vector<Reminder>,std::vector<ActionItem>,bool synthetic);
    void clear_attention_snapshot();
    void set_attention_demo(unsigned mode);
    // Host-only synthetic fixture selection; non-synthetic firmware cannot supply quota data.
    void set_usage_demo(unsigned mode);
    void set_status_link(bool active);
    void set_light_theme(bool on);
    bool light_theme() const;
    void set_clock_text(std::string time,std::string date);
    void set_brief_hour(unsigned hour);
    void clear_status_snapshot();
    bool apply_status_snapshot(std::string_view json,unsigned ttl_ms,unsigned age_seconds);
    // Host-only local PTT demo. Browser events originate exclusively from native buttons.
    void enable_ptt_demo(bool value);
    void enable_ptt_mode(unsigned mode);
    bool ptt_view(unsigned generation,std::string_view spec,unsigned ttl_ms);
    void clear_ptt_view();
    unsigned take_ptt_event();
    unsigned ptt_generation() const {return ptt_generation_;}
    bool ptt_update(unsigned generation,unsigned update,std::string_view text={});

private:
    enum class Page { Home, Apps, Updates, Settings, Cost, Timer, Details, Generated, Work, Blockers, Daily, ReportDetail, Reminders, Actions, MessageUpdates, ItemDetail, Completed };
    static void clicked(lv_event_t* event);
    void action(unsigned id);
    void render();
    void begin_sample();
    void refresh_header(uint64_t now);
    void render_work_summary(int width);
    void render_activity(int width, bool completed);
    void render_daily(int width,bool detail);
    void render_catchup(int width);
    void render_attention(int width,bool reminders);
    void render_needs_you(int width);
    void render_item_detail(int width);
    void open_item(unsigned id);
    Page detail_return_=Page::Blockers;
    unsigned detail_id_=0;
    std::string detail_title_;
    lv_obj_t* item_body_=nullptr;
    unsigned item_rendered_id_=0;
    std::string item_rendered_title_;
    int item_restore_y_=0;
    bool attention_visible() const;
    unsigned action_due_count() const;
    unsigned imminent_count() const;
    unsigned needs_count() const;
    void avatar(lv_obj_t* parent,int x,int y,bool attention,bool connected);
    bool reports_visible() const;
    bool work_visible() const;
    bool completed_visible() const;
    unsigned work_count(bool blockers) const;
    enum class Ptt {Off,Idle,Permission,Listening,Captured,Waiting,Sending,Reply,Error};
    void ptt_action();
    void ptt_cancel();
    void render_ptt(lv_obj_t* content,int width);
    Ptt ptt_=Ptt::Off;
    unsigned ptt_generation_=0,ptt_event_=0,ptt_error_=0;
    std::string ptt_transcript_;
    bool ptt_live_=false,status_linked_=false;
    uint64_t status_until_=0;
    bool host_clock_=false;
    unsigned brief_hour_=12;
    uint64_t ptt_view_until_=0;
    dotdock::Session session_;
    dotdock::SceneView generated_;
    dotdock::UsageGlance usage_;
    std::vector<WorkEntry> work_items_;
    struct CompletedEntry { std::string title, detail; };
    std::vector<CompletedEntry> completed_items_;
    bool completed_available_=false,completed_demo_=false;
    lv_obj_t* activity_list_=nullptr;
    Page activity_rendered_page_=Page::Home;
    int activity_restore_y_=0,activity_return_y_=0;
    bool activity_return_pending_=false;
    bool work_available_ = false, work_demo_ = false;
    std::vector<DailyReport> daily_reports_;
    bool reports_available_ = false, reports_demo_ = false;
    unsigned report_index_ = 0;
    lv_obj_t* report_body_=nullptr;
    std::string report_rendered_title_;
    int report_restore_y_=0;
    std::vector<Reminder> reminders_;
    std::vector<ActionItem> actions_;
    bool attention_available_ = false, attention_demo_ = false;
    lv_obj_t *root_ = nullptr, *content_ = nullptr, *clock_ = nullptr, *date_ = nullptr,
             *usage_label_ = nullptr, *usage_track_ = nullptr, *usage_fill_ = nullptr, *blocker_dot_ = nullptr, *ptt_badge_ = nullptr, *halo_ = nullptr, *eye_left_ = nullptr, *eye_right_ = nullptr;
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
