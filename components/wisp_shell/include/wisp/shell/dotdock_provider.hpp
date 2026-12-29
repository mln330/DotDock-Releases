#pragma once
#include <string>
#include <vector>

#include "wisp/base/result.hpp"
namespace wisp::shell::dotdock {
// Provider v1: bounded device protocol, not an account-login or identity API.
// Implementations belong on a worker. Revocation is confirmed by the owner service.
class TransportProvider {
public:
    static constexpr unsigned version = 1;
    virtual ~TransportProvider() = default;
    virtual Result<std::string> submit(std::string_view confirmed_request) = 0;
    virtual Result<std::string> poll(std::string_view opaque_cursor) = 0;
    virtual Result<void> ack(const std::vector<std::string>& ids) = 0;
    virtual Result<void> revoke() = 0;
};
}  // namespace wisp::shell::dotdock
