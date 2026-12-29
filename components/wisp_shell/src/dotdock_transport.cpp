#include "wisp/shell/dotdock_transport.hpp"

#include <algorithm>

#include "wisp/base/json.hpp"
namespace wisp::shell::dotdock {
namespace {
bool clean(std::string_view s) {
    return !s.empty() && s.size() <= 2048 &&
           s.find_first_of("\r\n\0", 0, 3) == std::string_view::npos;
}
bool origin_ok(std::string_view s) {
    if (!s.starts_with("https://") || s.size() > 253) return false;
    const auto host = s.substr(8);
    return host.find('.') != std::string_view::npos && !host.empty() &&
           std::all_of(host.begin(), host.end(), [](unsigned char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
           });
}
std::string encoded(std::string_view s) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~')
            out += char(c);
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}
}  // namespace
Result<std::string> Relay::request(net::Method method, std::string path, std::string body,
                                   int expected) {
    if (!origin_ok(credentials_.origin) || !clean(credentials_.site_token) ||
        !clean(credentials_.device_token))
        return Result<std::string>::err(ErrorCode::InvalidArgument,
                                        "invalid native relay configuration");
    net::HttpClientRequest req;
    req.method = method;
    req.url = credentials_.origin + path;
    req.body = std::move(body);
    req.headers = {{"OAI-Sites-Authorization", "Bearer " + credentials_.site_token},
                   {"Authorization", "Bearer " + credentials_.device_token},
                   {"Content-Type", "application/json"}};
    req.max_response_bytes = 16384;
    req.timeout_ms = 10000;
    const auto res = http_.request(req);
    if (res.transport != net::TransportError::None || res.status != expected || res.truncated ||
        res.body.size() > 16384)
        return Result<std::string>::err(ErrorCode::IoError, "relay unavailable");
    return Result<std::string>::ok(res.body);
}
Result<std::string> Relay::submit(std::string_view body) {
    if (body.size() > 4096)
        return Result<std::string>::err(ErrorCode::InvalidArgument, "request too large");
    auto value = from_json(body, 4);
    if (!value)
        return Result<std::string>::err(ErrorCode::InvalidArgument, "invalid confirmed request");
    const auto* confirmed = value.value().find("owner_confirmed");
    const auto* operation = value.value().find("operation");
    if (!confirmed || confirmed->type() != Value::Type::Bool || !confirmed->as_bool() ||
        !operation || operation->type() != Value::Type::String ||
        operation->as_string() != "today_brief")
        return Result<std::string>::err(ErrorCode::InvalidArgument,
                                        "physical confirmation required");
    return request(net::Method::Post, "/api/device/requests", std::string(body), 202);
}
Result<std::string> Relay::poll(std::string_view cursor) {
    if (cursor.size() > 256)
        return Result<std::string>::err(ErrorCode::InvalidArgument, "invalid cursor");
    return request(net::Method::Get,
                   "/api/device/inbox?after=" + encoded(cursor.empty() ? "0" : cursor), {}, 200);
}
Result<void> Relay::ack(const std::vector<std::string>& ids) {
    if (ids.size() > 16)
        return Result<void>::err(ErrorCode::InvalidArgument, "ack batch too large");
    List list;
    for (const auto& id : ids) {
        if (id.empty() || id.size() > 100)
            return Result<void>::err(ErrorCode::InvalidArgument, "invalid ack id");
        list.emplace_back(id);
    }
    auto result = request(net::Method::Post, "/api/device/ack",
                          to_json(Value(Map{{"ids", std::move(list)}})), 200);
    if (!result) return Result<void>::err(result.error().code, result.error().message);
    return Result<void>::ok();
}
}  // namespace wisp::shell::dotdock
