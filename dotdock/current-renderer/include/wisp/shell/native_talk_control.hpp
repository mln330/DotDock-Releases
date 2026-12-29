#pragma once
#include <cstdint>
#include <functional>

namespace wisp::shell {
// Local touchscreen state machine. Only an explicit completed tap starts
// capture. The same tap never also stops it, and the monotonic cap is enforced
// independently by the native capture worker.
class NativeTalkControl {
public:
    enum class Gesture { Start, Stop, Cancel };
    using Send = std::function<bool(Gesture)>;
    static constexpr uint64_t MaxRecordingMs = 10000;

    bool recording() const { return deadline_ != 0; }
    bool expired(uint64_t now) const { return recording() && now >= deadline_; }
    bool start(uint64_t now, const Send& send) {
        if(recording() || !send || !send(Gesture::Start))return false;
        deadline_=now+MaxRecordingMs;
        return true;
    }
    bool stop(const Send& send) {
        if(!recording())return false;
        deadline_=0;
        return send && send(Gesture::Stop);
    }
    void cancel(const Send& send) {
        if(!recording())return;
        deadline_=0;
        if(send)send(Gesture::Cancel);
    }
    // Worker already finished or failed. Never emit a second Stop/Cancel.
    void completed(){deadline_=0;}
private:
    uint64_t deadline_=0;
};
}
