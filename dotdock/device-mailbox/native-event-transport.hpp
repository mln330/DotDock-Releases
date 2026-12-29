#pragma once
#include "native-event-job.hpp"
namespace ddmail {
// Bound, single-attempt sender called only from a reserved network worker.
// No public HTTP server, arbitrary host, account bearer or signing secret.
// Caller must establish verified owner/box scope and a trusted UTC clock.
class CallbackSender {
    std::array<std::string,8> used_{};
    size_t usedCount_=0;
    uint64_t lastUtc_=0;
public:
    void clear(){for(auto& n:used_)n.clear();usedCount_=0;lastUtc_=0;}
    bool send(std::string_view envelope,const Key&,std::string_view owner,
              std::string_view scope,std::string_view box,uint64_t trustedUtcMs,
              std::string& receipt);
};
}
