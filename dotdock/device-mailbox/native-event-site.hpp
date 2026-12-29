#pragma once
#include "native-event-transport.hpp"
namespace ddmail {
enum class EventPumpResult { Empty, Sent, Failed };
// Synthetic paired event helper only. Uses a derived, domain-separated key,
// never exports the paired reader or account credential. No recurring model
// calls: a network worker may poll locally during a short commissioned window.
class PairedEventPump {
    CallbackSender sender_;
    std::string scope_;
public:
    void clear(){sender_.clear();scope_.clear();}
    EventPumpResult once(std::string_view origin,const Key& reader,std::string_view owner,
                         std::string_view box,uint64_t trustedUtcMs);
};
}
