#include "wisp/shell/dotdock_home.hpp"

#include <algorithm>
#include <cstdio>

#include "wisp/base/json.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#ifdef DOTDOCK_SYNTHETIC_DEMO
#include "wisp/shell/dotdock_fixture.hpp"
#endif
namespace wisp::shell {
namespace {
constexpr uint32_t bg = 0x141B1E, surface = 0x202B2E, text = 0xF1F3EF, muted = 0xA2B4B3,
                   teal = 0x73BDB1, orange = 0xDD9767, line = 0x344447;
#ifndef DOTDOCK_SYNTHETIC_DEMO
// A fixed local display exercise, not a Dot response, telemetry, or a remotely supplied view.
// Keep this literal separate from show_view(), which remains unavailable in production.
constexpr std::string_view local_workshop_sample = R"json({
  "version":2,"view_id":"sample-local-workshop","title":"Offline sample",
  "nodes":[
    {"type":"hero","icon":"material","label":"Example PLA","value":"380 g","detail":"Fixed sample values"},
    {"type":"rows","children":[
      {"type":"row","icon":"queue","label":"Print queue","primary":"3 jobs","secondary":"Demo"},
      {"type":"row","icon":"clock","label":"Print ETA","primary":"52m","secondary":"Demo"},
      {"type":"row","icon":"check","label":"Bed check","primary":"OK","secondary":"Demo"},
      {"type":"row","icon":"power","label":"Power","primary":"68 W","secondary":"Demo"}
    ]}
  ]
})json";
#endif
int64_t fixture_now() { return 1797984000 + static_cast<int64_t>(os::now_ms() / 1000); }
lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t colour, int radius = 18) {
    auto* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(colour), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}
lv_obj_t* label(lv_obj_t* parent, int x, int y, int w, const std::string& value, int size = 16,
                uint32_t colour = text, bool center = false) {
    auto* o = lv_label_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_width(o, w);
    lv_obj_set_style_text_font(o,
                               size >= 48   ? &lv_font_montserrat_48
                               : size >= 32 ? &lv_font_montserrat_32
                               : size >= 20 ? &lv_font_montserrat_24
                                            : ui::default_font(),
                               0);
    lv_obj_set_style_text_color(o, lv_color_hex(colour), 0);
    lv_label_set_long_mode(o, size >= 20 ? LV_LABEL_LONG_DOT : LV_LABEL_LONG_WRAP);
    if (size >= 20) lv_obj_set_height(o, size >= 48 ? 58 : size >= 32 ? 40 : 30);
    lv_label_set_text(o, value.c_str());
    if (center) lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
    return o;
}
lv_obj_t* button(lv_obj_t* parent, int x, int y, int w, int h, const std::string& title,
                 unsigned id, void* self, lv_event_cb_t callback, uint32_t colour = surface) {
    auto* o = box(parent, x, y, w, h, colour, 16);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(o, reinterpret_cast<void*>(static_cast<uintptr_t>(id)));
    lv_obj_add_event_cb(o, callback, LV_EVENT_CLICKED, self);
    auto* t = label(o, 2, 0, w - 4, title, 16, colour == teal ? bg : text, true);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 0);
    return o;
}
void progress(lv_obj_t* parent, int x, int y, int w, unsigned percent) {
    box(parent, x, y, w, 5, line, 3);
    box(parent, x, y, w * int(percent) / 100, 5, orange, 3);
}
void mic(lv_obj_t* parent, int x, int y) {
    box(parent, x + 5, y, 8, 15, bg, 5);
    auto* u = box(parent, x, y + 5, 18, 16, teal, 9);
    lv_obj_set_style_border_color(u, lv_color_hex(bg), 0);
    lv_obj_set_style_border_width(u, 2, 0);
    box(parent, x + 4, y + 3, 10, 12, teal, 0);
    box(parent, x + 5, y, 8, 15, bg, 5);
    box(parent, x + 8, y + 21, 2, 5, bg, 1);
    box(parent, x + 3, y + 26, 12, 2, bg, 1);
}
#ifdef DOTDOCK_SYNTHETIC_DEMO
const char* profile_name(unsigned p) {
    return p == 1 ? "Offline" : p == 2 ? "No reply" : p == 3 ? "Expired" : "Normal";
}
#endif
}  // namespace
void DotDockHome::set_usage_demo(unsigned mode) {
#ifdef DOTDOCK_SYNTHETIC_DEMO
    const auto now = os::now_ms();
    switch (mode) {
        case 0: usage_.set("Codex weekly",68,3*86400+6*3600,now); break;
        case 1: usage_.set("Codex weekly",9,85*60,now); break;
        case 2: usage_.set("Codex weekly",68,3*86400+6*3600,now,901); break;
        case 4: usage_.set("Codex 5-hour",42,47*60,now); break;
        case 5: usage_.set("Codex weekly",2,15*60,now); break;
        default: usage_.clear(); break;
    }
    shown_key_.clear();
    if (root_) refresh();
#else
    (void)mode;
#endif
}
void DotDockHome::set_identity(std::string name, uint32_t accent) {
    if (name.empty() || name.size() > 48) return;
    for (size_t i = 0; i < name.size();) {
        const unsigned char c = name[i];
        if (c < 32 || c == 127) return;
        if (c < 128) {
            ++i;
            continue;
        }
        size_t bad = 0;
        auto n = json_detail::utf8_sequence(name, i, &bad);
        if (!n) return;
        i += n;
    }
    name_ = std::move(name);
    accent_ = accent;
    shown_key_.clear();
    if (root_) render();
}
Result<void> DotDockHome::show_view(std::string_view spec) {
#ifndef DOTDOCK_SYNTHETIC_DEMO
    (void)spec;
    return Result<void>::err(ErrorCode::Unsupported, "Owner-authorized live views are not enabled");
#else
    auto result = generated_.load(spec);
    page_ = Page::Generated;
    shown_key_.clear();
    if (root_) refresh();
    return result;
#endif
}
void DotDockHome::start(lv_obj_t* parent, const hal::ScreenShape& shape) {
    const auto safe = hal::safe_rect(shape);
    width_ = safe.x2 - safe.x1 + 1;
    root_ = box(parent, safe.x1, safe.y1, width_, safe.y2 - safe.y1 + 1, bg, 0);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_EVENT_BUBBLE);
    date_ = label(root_, 20, 17, width_ - 100, "YOUR WORKSHOP", 16, muted);
    clock_ = label(root_, 20, 39, width_ - 110, "--:--", 32);
#ifdef DOTDOCK_SYNTHETIC_DEMO
    name_ = dotdock::fixture::display_name;
    session_.paired(true);
    generated_.load(dotdock::fixture::scene);
    usage_.set("Codex weekly",68,3*86400+6*3600,os::now_ms());
    auto* pill = box(root_, width_ - 74, 21, 54, 25, 0x393028, 12);
    label(pill, 0, 3, 54, "Demo", 16, orange, true);
#else
    auto* pill = box(root_, width_ - 106, 21, 94, 25, surface, 12);
    label(pill, 0, 3, 94, "Not linked", 16, muted, true);
#endif
    content_ = box(root_, 0, 78, width_, 346, bg, 0);
    const char* names[] = {"Home", "Apps", "Inbox", "Setup"};
    for (unsigned i = 0; i < 4; ++i)
        nav_[i] = button(root_, 12 + int(i) * (width_ - 16) / 4, 424, (width_ - 48) / 4, 52,
                         names[i], 100 + i, this, clicked);
    refresh();
}
void DotDockHome::clicked(lv_event_t* e) {
    const auto id = static_cast<unsigned>(
        reinterpret_cast<uintptr_t>(lv_obj_get_user_data(lv_event_get_current_target_obj(e))));
    static_cast<DotDockHome*>(lv_event_get_user_data(e))->action(id);
}
void DotDockHome::begin_sample() {
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if (session_.state() == dotdock::State::Queued || session_.state() == dotdock::State::Sending)
        return;
    note_.clear();
    listening_until_ = os::now_ms() + 1200;
    page_ = Page::Home;
#endif
}
void DotDockHome::action(unsigned id) {
    const auto now = fixture_now();
    if (id >= 100 && id <= 103) {
        page_ = static_cast<Page>(id - 100);
        session_.lock();
        note_.clear();
    } else if (id == 201)
        page_ = Page::Cost;
    else if (id == 203) {
#ifndef DOTDOCK_SYNTHETIC_DEMO
        // Only this on-device Apps button selects the fixed literal. No session or network operation.
        generated_.load(local_workshop_sample);
#endif
        page_ = Page::Generated;
    } else if (id == 202) {
        page_ = Page::Timer;
        if (!timer_until_) timer_until_ = os::now_ms() + 5 * 60 * 1000;
    } else if (id == 211)
        grams_ = std::min(grams_ + 25u, 5000u);
    else if (id == 212)
        grams_ = grams_ > 25 ? grams_ - 25 : 0;
    else if (id == 213)
        timer_until_ = timer_until_ ? 0 : os::now_ms() + 5 * 60 * 1000;
    else if (id == 301) {
        profile_ = (profile_ + 1) % 4;
    } else if (id == 302) {
        set_identity(name_ == "Dot" ? "Atlas" : "Dot", accent_);
    } else if (id == 303)
        page_ = Page::Details;
    else if (id == 401) {
        page_ = Page::Home;
        session_.reveal(now);
    } else if (id == 2) {
        listening_until_ = 0;
        page_ = Page::Home;
    } else if (id == 1) {
#ifdef DOTDOCK_SYNTHETIC_DEMO
        const auto state = session_.state();
        if (listening_until_)
            listening_until_ = os::now_ms();
        else if (state == dotdock::State::Confirm) {
            auto body = session_.confirm(now);
            if (body) {
                const auto accepted = to_json(Value(
                    Map{{"request_id", "demo-" + std::to_string(sequence_)}, {"state", "queued"}}));
                session_.accepted(202, accepted, now);
                queued_at_ = now;
            }
        } else if (state == dotdock::State::Ready && !session_.visible(now))
            session_.reveal(now);
        else
            begin_sample();
#endif
    }
    shown_key_.clear();
    refresh();
}
void DotDockHome::refresh() {
    if (!root_) return;
    const auto ms = os::now_ms();
    const auto now = fixture_now();
#ifdef DOTDOCK_SYNTHETIC_DEMO
    if (listening_until_ && ms >= listening_until_) {
        listening_until_ = 0;
        auto result = session_.prepare("demo-" + std::to_string(++sequence_),
                                       "Show a sample workshop brief", now);
        if (!result) note_ = "Give me a moment, then try again.";
    }
    session_.tick(now);
    if (session_.state() == dotdock::State::Queued && now - queued_at_ >= 2) {
        if (profile_ == 1)
            session_.offline();
        else if (profile_ == 2)
            session_.tick(queued_at_ + 61);
        else {
            auto envelope = Value(Map{
                {"version", 1},
                {"next_cursor", std::to_string(sequence_)},
                {"items",
                 List{Value(Map{
                     {"id", "card-" + std::to_string(sequence_)},
                     {"request_id", "demo-" + std::to_string(sequence_)},
                     {"kind", "reply"},
                     {"created_at", dotdock::utc_string(queued_at_)},
                     {"expires_at", dotdock::utc_string(now + 120)},
                     {"privacy", "private"},
                     {"title", "Workshop at a glance"},
                     {"blocks",
                      List{Value(Map{{"kind", "status"}, {"label", "Printer"}, {"value", "68%"}}),
                           Value(Map{{"kind", "text"},
                                     {"label", "Next up"},
                                     {"value", "Check calibration"}})}}})}}});
            session_.inbox(to_json(envelope), now);
            if (profile_ == 3) session_.tick(now + 121);
        }
    }
    char time[24];
    const auto mins = 9 * 60 + 41 + ms / 60000;
    std::snprintf(time, sizeof(time), "%llu:%02llu",
                  static_cast<unsigned long long>((mins / 60) % 12 ? (mins / 60) % 12 : 12),
                  static_cast<unsigned long long>(mins % 60));
    lv_label_set_text(clock_, time);
    lv_label_set_text(date_, "WED, DEC 23");
#endif
    const bool visible = session_.visible(now) != nullptr;
    const std::string key = std::to_string(int(page_)) + ":" +
                            std::to_string(int(session_.state())) + ":" + std::to_string(visible) +
                            ":" + std::to_string(bool(listening_until_)) + ":" +
                            std::to_string(profile_) + ":" + std::to_string(grams_) + ":" + note_ +
                            ":" + std::to_string(page_ == Page::Timer ? ms / 1000 : 0) +
                            (page_ == Page::Home && session_.state() == dotdock::State::Idle && !listening_until_ ? ":"+usage_.render_key(ms) : "");
    if (key != shown_key_) {
        shown_key_ = key;
        render();
    }
    if (halo_) lv_obj_set_style_border_opa(halo_, static_cast<lv_opa_t>(100 + (ms / 40) % 100), 0);
    if (eye_left_ && eye_right_) {
        const int h = (ms % 5000 > 4800) ? 3 : 7;
        lv_obj_set_height(eye_left_, h);
        lv_obj_set_height(eye_right_, h);
    }
}
void DotDockHome::render() {
    halo_ = eye_left_ = eye_right_ = nullptr;
    generated_.detach();
    lv_obj_clean(content_);
    const int w = width_;
    const auto now = fixture_now();
    const auto s = session_.state();
    const bool visible = session_.visible(now) != nullptr;
    const unsigned selected =
        page_ == Page::Cost || page_ == Page::Timer || page_ == Page::Generated ? 1
        : page_ == Page::Details                                                ? 3
                                                                                : unsigned(page_);
    for (unsigned i = 0; i < 4; ++i)
        lv_obj_set_style_bg_color(nav_[i], lv_color_hex(i == selected ? 0x314441 : bg), 0);
    auto title = [&](const std::string& t, const std::string& sub) {
        label(content_, 20, 12, w - 40, t, 28);
        label(content_, 20, 51, w - 40, sub, 16, muted);
    };
    auto primary = [&](const std::string& t, bool enabled = true) {
        auto* b = button(content_, 16, 250, w - 32, 60, t, 1, this, clicked, teal);
        if (!enabled) lv_obj_add_state(b, LV_STATE_DISABLED);
        return b;
    };
    if (page_ == Page::Home) {
        halo_ = box(content_, w / 2 - 40, 0, 80, 80, bg, 40);
        lv_obj_set_style_border_width(halo_, 1, 0);
        lv_obj_set_style_border_color(halo_, lv_color_hex(accent_), 0);
        auto* face = box(content_, w / 2 - 31, 9, 62, 62, 0x2B4342, 23);
        eye_left_ = box(face, 15, 27, 9, 7, orange, 4);
        eye_right_ = box(face, 38, 27, 9, 7, orange, 4);
        std::string heading = "Hi, I'm " + name_ + ".", sub = "A little help for your workshop.",
                    cta = "Ask " + name_;
        if (listening_until_) {
            heading = "Let's try a question.";
            sub = "Demo listening. Microphone is off.";
            cta = "Use sample question";
        } else if (s == dotdock::State::Confirm) {
            heading = "Ready to ask?";
            sub = "You choose what leaves the device.";
            cta = "Send sample to " + name_;
        } else if (s == dotdock::State::Queued) {
            heading = "Your question is sent.";
            sub = "Waiting for " + name_ + " to reply.";
            cta = "Waiting for reply";
        } else if (s == dotdock::State::Ready) {
            heading = visible ? "Here's your workshop." : "An update just for you.";
            sub = visible ? "A small check-in. A clearer next step."
                          : "Your reply stays private until you open it.";
            cta = visible ? "Ask another question" : "Open private update";
        } else if (s == dotdock::State::Failed) {
            heading = "Let's try that again.";
            sub = "No reply this time. You're in control.";
            cta = "Try again";
        } else if (s == dotdock::State::Expired) {
            heading = "Time for a fresh update.";
            sub = "That reply has expired.";
            cta = "Ask for an update";
        } else if (s == dotdock::State::Unpaired) {
            sub = "Your assistant, when you're ready to link.";
            cta = "Link your Dot first";
        }
        label(content_, 16, 88, w - 32, heading, 24, text, true);
        label(content_, 20, 124, w - 40, note_.empty() ? sub : note_, 16, muted, true);
        auto* card = box(content_, 16, 168, w - 32, 74, surface, 18);
        if (s == dotdock::State::Ready && !visible) {
            label(card, 16, 12, w - 64, "Private workshop update", 16);
            label(card, 16, 39, w - 64, "Only shown when you tap Open.", 16, muted);
        } else if (listening_until_ || s == dotdock::State::Confirm ||
                   s == dotdock::State::Queued) {
            label(card, 16, 10, w - 64, "SAMPLE QUESTION", 16, orange);
            label(card, 16, 35, w - 64, "How's the workshop looking?", 16);
        } else if (s == dotdock::State::Failed || s == dotdock::State::Expired) {
            label(card, 16, 12, w - 64, "Nothing was done on your behalf.", 16);
            label(card, 16, 39, w - 64, "Tap below when you're ready.", 16, muted);
        } else if (s == dotdock::State::Idle) {
            const auto u = usage_.state(os::now_ms());
            if (u == dotdock::UsageGlance::State::Fresh) {
                label(card, 14, 7, w - 60, usage_.label()+" / Demo",16,muted);
                const auto tint=usage_.percent()<=15?orange:teal;
                label(card,14,28,132,std::to_string(usage_.percent())+"% left",24,tint);
                label(card,150,35,w-196,"Reset "+usage_.reset_label(os::now_ms()),16,text,true);
                box(card,14,62,w-60,5,line,3);
                if (usage_.percent()>0) box(card,14,62,(w-60)*usage_.percent()/100,5,tint,3);
            } else if (u == dotdock::UsageGlance::State::Stale) {
                label(card,14,10,w-60,usage_.label()+" / Demo",16,muted);
                label(card,14,36,w-60,"Stale - refresh needed",16,orange);
            } else {
                label(card,14,10,w-60,"Usage unavailable / Demo",16,muted);
                label(card,14,36,w-60,"No current limit available",16,text);
            }
        } else if (s == dotdock::State::Unpaired) {
            label(card,14,10,w-60,"Usage not linked",16,muted);
            label(card,14,36,w-60,"No account usage available",16,text);
        } else {
            label(card, 16, 10, w - 64,
                  visible                         ? "Printer 68%  /  9 min left"
                  : s == dotdock::State::Unpaired ? "Your workbench"
                                                  : "Sample print",
                  16, orange);
            label(card, 16, 35, w - 64,
                  visible                         ? "Next: check calibration"
                  : s == dotdock::State::Unpaired ? "Local tools are ready to use."
                                                  : "68% complete / 9 min left",
                  16, text);
            if (s != dotdock::State::Unpaired) progress(card, 16, 61, w - 64, 68);
        }
        auto* b = primary(cta, s != dotdock::State::Queued && s != dotdock::State::Unpaired);
        if (s == dotdock::State::Idle) mic(b, 27, 13);
#ifdef DOTDOCK_SYNTHETIC_DEMO
        label(content_, 16, 318, w - 32, "Demo: mic off; no live Dot.", 16, muted, true);
#else
        label(content_, 16, 318, w - 32, "Local apps are ready to use.", 16, muted, true);
#endif
    } else if (page_ == Page::Apps) {
        title("Your workbench", "Useful little tools, right here.");
        button(content_, 16, 94, w - 32, 64, "Print cost", 201, this, clicked);
        button(content_, 16, 174, w - 32, 64, "Focus timer", 202, this, clicked);
#ifdef DOTDOCK_SYNTHETIC_DEMO
        button(content_, 16, 254, w - 32, 64, "Material planner  /  Generated", 203, this, clicked);
#else
        button(content_, 16, 254, w - 32, 64, "Explore sample display", 203, this, clicked);
#endif
    } else if (page_ == Page::Cost) {
        title("Print cost", "A local material estimate.");
        auto* c = box(content_, 16, 96, w - 32, 129, surface);
        char value[48];
        std::snprintf(value, sizeof(value), "$%.2f", grams_ * 24.0 / 1000);
        label(c, 18, 15, w - 68, value, 40, teal);
        label(c, 18, 72, w - 68, std::to_string(grams_) + " g  at  $24 / kg", 16, muted);
        button(content_, 16, 246, (w - 48) / 2, 54, "- 25 g", 212, this, clicked);
        button(content_, 32 + (w - 48) / 2, 246, (w - 48) / 2, 54, "+ 25 g", 211, this, clicked);
        label(content_, 20, 317, w - 40, "Material only; excludes power and time.", 16, muted);
    } else if (page_ == Page::Timer) {
        title("A little focus", "One thing at a time.");
        const auto remain = timer_until_ > os::now_ms() ? (timer_until_ - os::now_ms()) / 1000 : 0;
        char value[24];
        std::snprintf(value, sizeof(value), "%02llu:%02llu",
                      static_cast<unsigned long long>(remain / 60),
                      static_cast<unsigned long long>(remain % 60));
        label(content_, 20, 120, w - 40, value, 64, teal, true);
        button(content_, 16, 246, w - 32, 56, timer_until_ ? "Stop timer" : "Start five minutes",
               213, this, clicked, teal);
        label(content_, 20, 317, w - 40, "Local timer. No sound in this demo.", 16, muted);
    } else if (page_ == Page::Updates) {
        title("Updates", "A quiet place for things worth knowing.");
        if (s == dotdock::State::Ready) {
            auto* a = button(content_, 16, 104, w - 32, 116, "", 401, this, clicked);
            label(a, 18, 17, w - 68, "Workshop update", 24);
            label(a, 18, 57, w - 68, "Private reply. Tap to open.", 16, muted);
        } else {
            auto* c = box(content_, 16, 104, w - 32, 116, surface);
            label(c, 18, 17, w - 68, "All quiet for now", 24);
            label(c, 18, 57, w - 68, "Ask " + name_ + " for a sample update.", 16, muted);
        }
        label(content_, 20, 266, w - 40, "Private details stay off the idle screen.", 16, teal);
    } else if (page_ == Page::Settings) {
        title("Make it yours", "Simple choices. Private by default.");
        button(content_, 16, 98, w - 32, 54, "Display name: " + name_, 302, this, clicked);
#ifdef DOTDOCK_SYNTHETIC_DEMO
        button(content_, 16, 166, w - 32, 54, std::string("Demo reply: ") + profile_name(profile_),
               301, this, clicked);
#else
        label(content_, 20, 177, w - 40, "Dot connection is not configured.", 16, muted);
#endif
        button(content_, 16, 234, w - 32, 54, "Connection details", 303, this, clicked);
        label(content_, 20, 311, w - 40, "No account credentials on this device.", 16, teal);
    } else if (page_ == Page::Generated) {
        auto view_title = generated_.title();
#ifdef DOTDOCK_SYNTHETIC_DEMO
        if (view_title.starts_with("SAMPLE: ")) view_title.erase(0, 8);
#endif
        label(content_, 20, 12, w - 40, view_title.empty() ? "View unavailable" : view_title, 28);
        auto* area = box(content_, 16, 55, w - 32, 263, bg, 0);
        lv_obj_add_flag(area, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(area, LV_DIR_VER);
        generated_.render(area);
        lv_obj_set_scrollbar_mode(area, LV_SCROLLBAR_MODE_ON);
        lv_obj_set_style_width(area, 3, LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_color(area, lv_color_hex(teal), LV_PART_SCROLLBAR);
        lv_obj_update_layout(area);
        if (lv_obj_get_scroll_bottom(area)>0) label(content_, 20, 323, w - 40, "Swipe up for more", 16, muted, true);
    } else {
        title("Connection details", "Advanced status");
        label(content_, 20, 104, w - 40, std::string("Dot: ") + dotdock::status(s), 16, teal);
        label(content_, 20, 153, w - 40,
              "No account linked\nVoice input is disabled\nNo external actions\nPrivate replies "
              "hide after 30 seconds",
              16, muted);
        label(content_, 20, 276, w - 40, "Demo uses fixed sample data.\nNo real relay connection.",
              16, orange);
    }
}
}  // namespace wisp::shell
