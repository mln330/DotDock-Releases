#pragma once
#include <string>
#include <array>
#include <functional>
#include <vector>
#include <atomic>
#include <memory>

#include "lvgl.h"
#include "wisp/hal/display_geometry.hpp"
#include "wisp/shell/dotdock.hpp"
#include "wisp/shell/dotdock_scene.hpp"
#include "wisp/shell/dotdock_usage_glance.hpp"
#include "wisp/shell/dotdock_runway.hpp"
#include "wisp/shell/dotdock_daily.hpp"
#include "wisp/shell/dotdock_idle_cards.hpp"
#include "wisp/shell/native_talk_control.hpp"
namespace wisp::shell {
// UI-thread owned appliance shell. Identity is presentation, never account authority.
class DotDockHome {
public:
    void start(lv_obj_t* parent, const hal::ScreenShape& shape);
    void refresh();
    void set_idle_standby(bool suspended);
    // UI-thread only; runtime must authenticate, authorize and commit envelope sequence first.
    // There is intentionally no live producer or network callback in this compositor.
    bool apply_idle_snapshot(std::string_view plaintext,uint64_t issued_ms,uint64_t expires_ms,uint64_t trusted_ms);
    void clear_idle_snapshot();
    unsigned idle_feed_categories() const;
    // Local Wi-Fi only; no Dot authority or account token. UI callback posts navigation.
    void set_wifi_setup(std::function<void()> open, std::function<bool()> connected);
    // UI-owned read of the settings cache; write queues one validated local
    // setting on the existing storage worker. No account/network authority.
    struct DisplayPreferences { int brightness=200, timeout_s=60, text_size=0, idle_cards=1, idle_categories=dotdock::IdleDefault, idle_delay_s=120; };
    enum class DisplayPreference { Brightness, Timeout, TextSize, IdleCards, IdleCategories, IdleDelay };
    void set_display_preferences(std::function<DisplayPreferences()> read,
                                 std::function<bool(DisplayPreference,int,std::function<void(bool)>)> write,
                                 std::string build_version);

    // Native outbound OTA status only. Check/install/cancel merely enqueue a
    // command on the protected worker, never perform network or flash in UI.
    struct SoftwareUpdateStatus {
        bool configured=false, busy=false, available=false, restarting=false;
        bool checking=false, auto_enabled=false, auto_saving=false, banner=false, pref_error=false;
        unsigned percent=0;
        std::string version, message;
        bool operator==(const SoftwareUpdateStatus&) const=default;
    };
    enum class SoftwareUpdateAction { Check, Install, Cancel, AutoOn, AutoOff };
    void set_software_update(std::function<SoftwareUpdateStatus()> read,
                             std::function<bool(SoftwareUpdateAction)> request);

    // Explicit commissioning only; no real owner link, credentials or voice.
    enum class PairAction { Begin, CompareConfirmed, Cancel, Sample, UnlinkConfirmed };
    enum class PairUi { Idle, Starting, Offer, Compare, Confirming, Active, Requesting, Failed };
    void set_pairing_qa(std::function<void(PairAction,unsigned)> action,std::string origin={});
    void set_durable_pairing(std::function<void(PairAction,unsigned)> action,std::string origin);
    void set_durable_device_link(bool active);
    enum class UnlinkUi { None, Pending, Failed };
    void set_durable_unlink_state(UnlinkUi state);
    // Only the physical protected worker can install this callback.
    void set_durable_site_selector(std::function<bool(std::string)> request);
    void set_durable_site_save_result(bool ok);
    enum class DurableVoiceUi { Idle, Connecting, WaitingPhone, Unavailable, TimedOut, WaitingNative, Cancelling, RelayFailed };
    using NativeAudioGesture=NativeTalkControl::Gesture;
    void set_native_audio_gesture(std::function<bool(NativeAudioGesture)> fn);
    void cancel_native_audio_recording();
    void set_durable_voice_state(DurableVoiceUi state);
    enum class NativeVoiceProgress { Unknown, Queued, Processing, Failed };
    void set_native_voice_progress(NativeVoiceProgress stage);
    enum class NativeReplyAudio { None, Waiting, Playing, Skipped, Unavailable, Complete };
    void set_native_reply_audio(NativeReplyAudio state);
    bool voice_view_visible(std::string_view request) const;
    bool mirror_talk_available() const;
    bool pairing_qa_update(unsigned generation,PairUi state,std::string_view public_payload={});
    bool pairing_qa_view(unsigned generation,std::string_view view);
    // Caller must establish owner authorization before supplying a real view.
    Result<void> show_view(std::string_view spec);
    struct SavedApp { std::string title, spec; uint64_t issued=0; };
    using SavedApps=std::array<SavedApp,3>;
    enum class AppsAction { Hide, Save, Remove };
    // UI callback only queues a local mutation; the durable worker owns flash.
    using AppsRequest=std::function<bool(AppsAction,unsigned,unsigned,SavedApp)>;
    void set_apps_manager(AppsRequest);
    void set_apps_state(unsigned hidden,SavedApps apps,unsigned generation,bool linked,
                        uint64_t trusted_now,std::string note={});
    Result<void> show_public_view(std::string_view spec,uint64_t issued,unsigned ttl_ms);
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
    enum class Page { Home, Apps, Updates, Settings, Cost, Timer, Details, Generated, Work, Blockers, Daily, ReportDetail, Reminders, Actions, MessageUpdates, ItemDetail, Completed, Pairing, DisplaySettings, ScreenTimeout, TextSize, UnlinkConfirm, SiteEntry, SiteReview, SoftwareUpdate, SiteHelp, ManageApps, Allowance, Routines, CatchupDetail, Watchtower, NextDot, BriefingLibrary, BriefingRead, DeliveryReceipts, QuickReask, IdleCategories, IdleDelay, SiteLinkReview };
    static void clicked(lv_event_t* event);
    void finish_native_audio_recording();
    static void site_text_changed(lv_event_t* event);
    void action(unsigned id);
    void render();
    void render_apps(int width,bool manage);
    void clear_app_reply();
    void clear_saved_apps();
    void app_change(AppsAction,unsigned,SavedApp);
    uint64_t app_now() const;
    AppsRequest apps_request_;
    SavedApps saved_apps_{};
    SavedApp pending_app_{};
    unsigned apps_hidden_=0,apps_generation_=0;
    bool apps_linked_=false,apps_busy_=false;
    int opened_app_=-1;
    uint64_t app_offer_until_=0,apps_clock_=0,apps_clock_mono_=0;
    std::string apps_note_;
    void begin_sample();
    void refresh_header(uint64_t now);
    void render_work_summary(int width);
    void render_activity(int width, bool completed);
    void render_daily(int width,bool detail);
    void render_catchup(int width);
    void render_routines(int width);
    void clear_daily_history(bool expired=false);
    bool routine_status_visible() const;
    dotdock::DailyHistory daily_history_;
    Page routine_return_=Page::Updates;
    uint64_t archive_selected_=0,archive_observed_=0;
    bool routine_has_snapshot_=false;
    void render_attention(int width,bool reminders);
    void render_needs_you(int width);
    void render_allowance(int width);
    dotdock::QuietSignal quiet_signal() const;
    std::string quiet_caption(bool idle) const;
    void refresh_idle_cards(uint64_t now);
    void close_idle_cards();
    static void idle_clicked(lv_event_t* event);
    lv_obj_t* idle_overlay_=nullptr;
    lv_obj_t* idle_title_=nullptr;
    lv_obj_t* idle_value_=nullptr;
    lv_obj_t* idle_detail_=nullptr;
    lv_obj_t* idle_indicator_=nullptr;
    lv_obj_t* idle_meter_=nullptr;
    lv_obj_t* idle_meter_fill_=nullptr;
    lv_obj_t* idle_source_=nullptr;
    lv_obj_t* idle_chart_=nullptr;
    lv_obj_t* idle_legend_opened_=nullptr;
    lv_obj_t* idle_legend_closed_=nullptr;
    std::array<lv_obj_t*,14> idle_bars_{};
    std::array<lv_obj_t*,7> idle_days_{},idle_unknown_{};
    dotdock::IdleFeed idle_feed_;
    std::string idle_current_id_;
    uint64_t idle_current_since_=0;
    void paint_idle_card(const dotdock::IdleCard&,unsigned,unsigned,uint64_t);
    uint64_t idle_started_=0,idle_dismissed_=0;
    bool idle_suspended_=false;
    std::string idle_key_;
    void render_item_detail(int width);
    void render_pairing_qa(int width);
    void render_display_preferences(int width);
    void render_software_update(int width);
    void refresh_software_update(uint64_t now, bool force=false);
    std::function<SoftwareUpdateStatus()> read_software_update_;
    std::function<bool(SoftwareUpdateAction)> request_software_update_;
    SoftwareUpdateStatus software_update_;
    std::string software_update_action_note_;
    uint64_t software_update_sample_=0;
    lv_obj_t* software_update_progress_=nullptr;

    void refresh_display_preferences(uint64_t now,bool force=false);
    void change_display_preference(DisplayPreference which,int value);
    int reading_font_px() const;
    // Compact cards have fixed touch geometry. Their data labels increase
    // by 2/4px while the detail reader can grow to 24px body text.
    int compact_body_font_px() const {return 16+2*display_preferences_.text_size;}
    int compact_title_font_px() const {return 20+2*display_preferences_.text_size;}
    std::function<DisplayPreferences()> read_display_preferences_;
    std::function<bool(DisplayPreference,int,std::function<void(bool)>)> write_display_preference_;
    DisplayPreferences display_preferences_;
    std::string build_version_,display_save_status_;
    DisplayPreference pending_display_preference_=DisplayPreference::Brightness;
    int pending_display_value_=0;
    uint64_t pending_display_until_=0,display_sample_ms_=0;
    std::shared_ptr<std::atomic<int>> pending_display_result_;
    void cancel_pairing_qa();
    std::function<void(PairAction,unsigned)> pairing_action_;
    std::function<bool(NativeAudioGesture)> native_audio_gesture_;
    NativeTalkControl native_talk_;
    bool durable_pairing_=false,durable_device_link_=false,has_linked_public_view_=false;
    DurableVoiceUi durable_voice_ui_=DurableVoiceUi::Idle;
    NativeVoiceProgress native_voice_progress_=NativeVoiceProgress::Unknown;
    uint64_t durable_voice_until_=0,native_voice_wait_since_=0;
    bool native_voice_slow_=false;
    NativeReplyAudio native_reply_audio_=NativeReplyAudio::None;
    lv_obj_t* generated_body_=nullptr;
    std::string generated_rendered_id_;
    PairUi pairing_state_=PairUi::Idle;
    UnlinkUi unlink_ui_=UnlinkUi::None;
    std::function<bool(std::string)> site_selector_;
    std::string site_draft_,site_error_;
    bool site_saving_=false;
    unsigned pairing_generation_=0;
    std::string pairing_public_,pairing_origin_;

    void open_item(unsigned id);
    std::function<void()> open_wifi_;
    std::function<bool()> wifi_connected_;
    bool wifi_ready_=false;
    Page detail_return_=Page::Blockers;
    unsigned detail_id_=0;
    std::string detail_title_;
    lv_obj_t* item_body_=nullptr;
    unsigned item_rendered_id_=0;
    std::string item_rendered_title_;
    int item_restore_y_=0;
    bool attention_visible() const;
    bool reminders_visible() const;
    bool actions_visible() const;
    bool attention_any_visible() const{return reminders_visible()||actions_visible();}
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
    dotdock::AllowanceRunway runway_;
    std::vector<WorkEntry> work_items_;
    struct CompletedEntry { std::string title, detail; };
    std::vector<CompletedEntry> completed_items_;
    bool completed_available_=false,completed_demo_=false;
    lv_obj_t* activity_list_=nullptr;
    lv_obj_t* settings_list_=nullptr;
    int settings_restore_y_=0;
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
    bool reminders_available_=false,actions_available_=false,attention_demo_=false;
    lv_obj_t *root_ = nullptr, *content_ = nullptr, *clock_ = nullptr, *date_ = nullptr,
             *usage_label_ = nullptr, *usage_track_ = nullptr, *usage_fill_ = nullptr, *blocker_dot_ = nullptr, *ptt_badge_ = nullptr, *halo_ = nullptr, *eye_left_ = nullptr, *eye_right_ = nullptr;
    lv_obj_t* nav_[4]{};
    std::string name_ = "Dot", shown_key_, note_, header_usage_text_;
    int header_usage_style_=-1, header_attention_=-1, nav_selected_=-1, nav_theme_=-1, avatar_eye_height_=-1, halo_opa_=-1;
    uint32_t accent_ = 0x73BDB1;
    Page page_ = Page::Home;
    unsigned sequence_ = 0, profile_ = 0, grams_ = 235;
    uint64_t listening_until_ = 0, timer_until_ = 0, timer_last_seconds_ = 0;
    lv_obj_t* timer_value_=nullptr,*timer_button_label_=nullptr;bool timer_last_running_=false;
    int64_t queued_at_ = 0;
    int width_ = 320;
};
}  // namespace wisp::shell
