#pragma once
#include "wisp/net/http.hpp"
#include "wisp/shell/dotdock.hpp"
#include "wisp/shell/dotdock_provider.hpp"
namespace wisp::shell::dotdock {
struct Credentials {
    std::string origin, site_token, device_token;
};
// Blocking transport primitive: call only from a worker, post results to the UI-owned
// Session. No automatic retry of POST, redirects, token logging or scene exposure.
class Relay : public TransportProvider {
public:
    Relay(net::HttpClient& http, Credentials credentials)
        : http_(http), credentials_(std::move(credentials)) {}
    Result<std::string> submit(std::string_view confirmed_body) override;
    Result<std::string> poll(std::string_view cursor) override;
    Result<void> ack(const std::vector<std::string>& ids) override;
    Result<void> revoke() override {
        return Result<void>::err(ErrorCode::Unsupported,
                                 "Owner-side revocation is not implemented");
    }

private:
    Result<std::string> request(net::Method method, std::string path, std::string body,
                                int expected);
    net::HttpClient& http_;
    Credentials credentials_;
};
}  // namespace wisp::shell::dotdock
