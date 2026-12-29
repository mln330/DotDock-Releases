#include <iostream>
#include <iterator>

#include "wisp/shell/dotdock.hpp"
using namespace wisp::shell::dotdock;
int main(int argc, char**) {
    constexpr int64_t now = 1797984000;
    Session s;
    s.paired(true);
    if (!s.prepare("req-interop", "SYNTHETIC only", now)) return 1;
    auto body = s.confirm(now);
    if (!body) return 2;
    if (argc == 1) {
        std::cout << body.value();
        return 0;
    }
    if (!s.accepted(202, R"({"request_id":"req-interop","state":"queued"})", now)) return 3;
    const std::string envelope((std::istreambuf_iterator<char>(std::cin)), {});
    auto reply = s.inbox(envelope, now);
    if (!reply || reply.value().size() != 1 || s.state() != State::Ready || s.visible(now))
        return 4;
    s.reveal(now);
    const auto* card = s.visible(now);
    if (!card || card->title != "Synthetic cross-language reply" || card->blocks.size() != 1)
        return 5;
    auto duplicate = s.inbox(envelope, now);
    if (!duplicate || duplicate.value().size() != 1) return 6;
    std::cout
        << "PASS C++ request -> actual Worker -> correlated private card -> C++ reveal/dedup\n";
}
