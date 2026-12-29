#pragma once
#include "native-client.hpp"
#include "native-pairing.hpp"
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
#include "native-event-site.hpp"
#endif
namespace ddmail {
// Synthetic QA: time must come from a trusted clock. No account token or
// stored credential input. UI/bench explicitly invokes accept_code only
// after the person compares the two independent display codes.
enum class PairStep { Idle, WaitingOwner, Compare, WaitingActivation, Active, Failed };
const char* pairing_step_name(PairStep);
struct PairCommand { std::string action,origin,code;uint64_t utc_ms=0;unsigned sample=0; };
bool parse_pair_command(std::string_view,PairCommand&);
class PairingClient {
    PairingEphemeral ephemeral_;
    PairingSecrets secrets_;
    PairingOffer offer_{};
    std::string origin_;
    PairStep step_=PairStep::Idle;
    uint64_t lastUtc_=0,nextPoll_=0,lastSeq_=0;
    std::string pendingId_,phoneVoiceId_;
    uint64_t phoneVoiceExpires_=0;
    bool phoneVoiceAttempted_=false;
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
    PairedEventPump eventPump_;
#endif
    bool active_time_valid(uint64_t now);
    void paired_context(TestRead&,uint64_t now) const;
    void fail();
    bool time_valid(uint64_t now);
public:
    bool begin(std::string_view origin,uint64_t trustedUtcMs);
    PairStep poll(uint64_t trustedUtcMs);
    bool accept_code(std::string_view confirmedCode,uint64_t trustedUtcMs);
    void cancel();
    PairStep step() const{return step_;}
    std::string public_offer_json() const;
    std::string_view compare_code() const{return step_==PairStep::Compare?secrets_.code:std::string_view{};}
    // Synthetic paired transport: keys stay internal; no caller can supply them.
    #ifdef DOTDOCK_HEADLESS_MAILBOX_QA
    EventPumpResult poll_event(uint64_t trustedUtcMs);
#endif
    bool request_phone_voice(uint64_t trustedUtcMs,std::string& requestId,uint64_t& expires);
    bool fetch_phone_voice(uint64_t trustedUtcMs,std::string& output,uint64_t& sequence,std::string& requestId);
    bool request_sample(unsigned sample,uint64_t trustedUtcMs,std::string& box,std::string& requestId);
    bool fetch_sample(uint64_t trustedUtcMs,std::string& output,uint64_t& sequence,std::string& requestId);
};
}
