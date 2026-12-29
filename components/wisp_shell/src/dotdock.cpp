#include "wisp/shell/dotdock.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "wisp/base/json.hpp"
namespace wisp::shell::dotdock {
namespace {
std::string str(const Value& v, const char* key) {
    const auto* p = v.find(key);
    return p && p->type() == Value::Type::String ? p->as_string() : std::string{};
}
int64_t num(const Value& v, const char* key) {
    const auto* p = v.find(key);
    return p && p->type() == Value::Type::Int ? p->as_int() : 0;
}
bool token(std::string_view s) {
    return !s.empty() && s.size() <= 64 && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '-' || c == '_';
    });
}
Result<void> invalid() {
    return Result<void>::err(ErrorCode::InvalidArgument, "invalid relay response");
}
}  // namespace
std::string utc_string(int64_t epoch) {
    using namespace std::chrono;
    const sys_seconds t{seconds{epoch}};
    const auto d = floor<days>(t);
    const year_month_day date{d};
    const hh_mm_ss clock{t - d};
    char out[32];
    std::snprintf(out, sizeof(out), "%04d-%02u-%02uT%02d:%02d:%02d.000Z", int(date.year()),
                  unsigned(date.month()), unsigned(date.day()), int(clock.hours().count()),
                  int(clock.minutes().count()), int(clock.seconds().count()));
    return out;
}
int64_t utc_epoch(std::string_view text) {
    using namespace std::chrono;
    if (text.size() != 24 || text.substr(19) != ".000Z") return 0;
    int y = 0, m = 0, d = 0, h = 0, min = 0, s = 0, n = 0;
    const std::string input(text);
    if (std::sscanf(input.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d.000Z%n", &y, &m, &d, &h, &min, &s,
                    &n) != 6 ||
        n != 24 || y < 1970 || y > 2100 || h < 0 || h > 23 || min < 0 || min > 59 || s < 0 ||
        s > 59)
        return 0;
    const year_month_day date{year{y}, month{unsigned(m)}, day{unsigned(d)}};
    if (!date.ok()) return 0;
    const int64_t result =
        duration_cast<seconds>(sys_days{date}.time_since_epoch()).count() + h * 3600 + min * 60 + s;
    return utc_string(result) == text ? result : 0;
}
const char* status(State s) {
    switch (s) {
        case State::Unpaired:
            return "Dot not paired";
        case State::Idle:
            return "Connected / no update";
        case State::Confirm:
            return "Confirm request on device";
        case State::Sending:
            return "Sending request";
        case State::Queued:
            return "Accepted / waiting for Dot";
        case State::Ready:
            return "Response ready";
        case State::Approval:
            return "Open ChatGPT on phone";
        case State::Failed:
            return "Connection failed / retry manually";
        case State::Expired:
            return "Update expired";
    }
    return "Unavailable";
}
void Session::paired(bool value) {
    paired_ = value;
    state_ = value ? State::Idle : State::Unpaired;
    lock();
    card_ = {};
    request_id_.clear();
    text_.clear();
    cursor_.clear();
    seen_.clear();
}
Result<void> Session::prepare(std::string id, std::string text, int64_t now) {
    if (!paired_) return Result<void>::err(ErrorCode::Unsupported, "Dot not paired");
    if (state_ == State::Sending || state_ == State::Queued)
        return Result<void>::err(ErrorCode::Busy, "request outstanding");
    if (!token(id) || text.empty() || text.size() > 256 || now <= 0)
        return Result<void>::err(ErrorCode::InvalidArgument, "invalid request or clock");
    if (last_sent_ && (now < last_sent_ || now - last_sent_ < 10))
        return Result<void>::err(ErrorCode::Busy, "rate limited");
    request_id_ = std::move(id);
    text_ = std::move(text);
    started_ = now;
    card_ = {};
    lock();
    state_ = State::Confirm;
    return Result<void>::ok();
}
Result<std::string> Session::confirm(int64_t now) {
    if (state_ != State::Confirm || now < started_ || now - started_ > 60)
        return Result<std::string>::err(ErrorCode::InvalidArgument, "confirmation expired");
    state_ = State::Sending;
    started_ = last_sent_ = now;
    return Result<std::string>::ok(to_json(Value(Map{{"version", 1},
                                                     {"request_id", request_id_},
                                                     {"operation", "today_brief"},
                                                     {"text", text_},
                                                     {"created_at", utc_string(now)},
                                                     {"owner_confirmed", true}})));
}
Result<void> Session::accepted(int code, std::string_view json, int64_t now) {
    if (state_ != State::Sending) return invalid();
    tick(now);
    if (state_ != State::Sending) return invalid();
    if (json.size() > 2048 || code != 202) {
        offline();
        return invalid();
    }
    auto v = from_json(json, 4);
    if (!v || str(v.value(), "request_id") != request_id_ || str(v.value(), "state") != "queued") {
        offline();
        return invalid();
    }
    state_ = State::Queued;
    text_.clear();
    return Result<void>::ok();
}
Result<std::vector<std::string>> Session::inbox(std::string_view json, int64_t now) {
    using Out = Result<std::vector<std::string>>;
    if (!paired_ || now <= 0 || json.size() > 16384)
        return Out::err(ErrorCode::InvalidArgument, "invalid inbox");
    auto v = from_json(json, 8);
    if (!v || num(v.value(), "version") != 1)
        return Out::err(ErrorCode::InvalidArgument, "invalid inbox version");
    const auto* items = v.value().find("items");
    const auto cursor = str(v.value(), "next_cursor");
    if (!items || items->type() != Value::Type::List || items->as_list().size() > 8 ||
        cursor.size() > 256)
        return Out::err(ErrorCode::InvalidArgument, "invalid inbox bounds");
    // Validate the entire batch before changing cursor, dedup state or visible content.
    std::vector<Card> cards;
    for (const auto& x : items->as_list()) {
        Card c{str(x, "id"),
               str(x, "request_id"),
               str(x, "kind"),
               str(x, "title"),
               str(x, "spoken"),
               str(x, "privacy"),
               utc_epoch(str(x, "created_at")),
               utc_epoch(str(x, "expires_at")),
               {}};
        const auto* blocks = x.find("blocks");
        if (!token(c.id) || !token(c.request_id) || c.title.size() > 160 ||
            c.spoken.size() > 1024 || (c.privacy != "private" && c.privacy != "glance") ||
            c.created_at <= 0 || c.created_at > now + 30 || c.expires_at <= c.created_at ||
            c.expires_at - c.created_at > 86400 ||
            (c.kind != "reply" && c.kind != "card" && c.kind != "approval_required" &&
             c.kind != "error") ||
            !blocks || blocks->type() != Value::Type::List || blocks->as_list().size() > 8)
            return Out::err(ErrorCode::InvalidArgument, "invalid card");
        for (const auto& b : blocks->as_list()) {
            Block block{str(b, "kind"), str(b, "label"), str(b, "value")};
            if ((block.kind != "text" && block.kind != "status" && block.kind != "metric") ||
                block.label.size() > 80 || block.value.size() > 512)
                return Out::err(ErrorCode::InvalidArgument, "invalid block");
            c.blocks.push_back(std::move(block));
        }
        cards.push_back(std::move(c));
    }
    std::vector<std::string> ack;
    tick(now);
    for (auto& c : cards) {
        // Unsolicited/proactive and stale request cards are disabled for this spike.
        if (c.request_id != request_id_) continue;
        ack.push_back(c.id);
        if (std::find(seen_.begin(), seen_.end(), c.id) != seen_.end()) continue;
        seen_.push_back(c.id);
        if (seen_.size() > 64) seen_.pop_front();
        if (state_ != State::Queued || c.expires_at <= now || c.created_at < started_) continue;
        card_ = std::move(c);
        lock();
        state_ = card_.kind == "approval_required" ? State::Approval
                 : card_.kind == "error"           ? State::Failed
                                                   : State::Ready;
        speech_failed_ = false;
    }
    cursor_ = cursor;
    return Out::ok(std::move(ack));
}
void Session::tick(int64_t now) {
    if ((state_ == State::Sending || state_ == State::Queued || state_ == State::Confirm) &&
        (now < started_ || now - started_ >= 60)) {
        state_ = State::Failed;
        text_.clear();
    }
    if (!card_.id.empty() && now >= card_.expires_at) {
        state_ = State::Expired;
        card_ = {};
        lock();
    }
    if (now >= reveal_until_) revealed_ = false;
}
void Session::offline() {
    state_ = paired_ ? State::Failed : State::Unpaired;
    text_.clear();
    lock();
}
void Session::lock() {
    revealed_ = false;
    reveal_until_ = 0;
}
void Session::reveal(int64_t now) {
    revealed_ = true;
    reveal_until_ = now + 30;
}
const Card* Session::visible(int64_t now) const {
    if (state_ != State::Ready || now < card_.created_at || now >= card_.expires_at) return nullptr;
    return card_.privacy == "glance" || (revealed_ && now < reveal_until_) ? &card_ : nullptr;
}
}  // namespace wisp::shell::dotdock
