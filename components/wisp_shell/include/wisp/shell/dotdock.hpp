#pragma once
// DotDock device protocol v1. Portable, UI-thread owned; transport workers post results.
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

#include "wisp/base/result.hpp"
#include "wisp/base/value.hpp"
namespace wisp::shell::dotdock {
enum class State { Unpaired, Idle, Confirm, Sending, Queued, Ready, Approval, Failed, Expired };
const char* status(State state);
std::string utc_string(int64_t epoch);
int64_t utc_epoch(std::string_view text);
struct Block {
    std::string kind, label, value;
};
struct Card {
    std::string id, request_id, kind, title, spoken, privacy;
    int64_t created_at = 0, expires_at = 0;
    std::vector<Block> blocks;
};
// Times are UTC epoch seconds, never uptime; callers must reject an unset clock.
class Session {
public:
    void paired(bool value);
    Result<void> prepare(std::string request_id, std::string text, int64_t now);
    Result<std::string> confirm(int64_t now);
    Result<void> accepted(int http_status, std::string_view json, int64_t now);
    Result<std::vector<std::string>> inbox(std::string_view json, int64_t now);
    void tick(int64_t now);
    void offline();
    void lock();
    void reveal(int64_t now);
    void speech_failed() { speech_failed_ = true; }
    State state() const { return state_; }
    const Card* visible(int64_t now) const;
    const std::string& cursor() const { return cursor_; }
    bool text_only() const { return speech_failed_; }

private:
    State state_ = State::Unpaired;
    bool paired_ = false, revealed_ = false, speech_failed_ = false;
    std::string request_id_, text_, cursor_;
    int64_t started_ = 0, last_sent_ = 0, reveal_until_ = 0;
    Card card_;
    std::deque<std::string> seen_;
};
}  // namespace wisp::shell::dotdock
