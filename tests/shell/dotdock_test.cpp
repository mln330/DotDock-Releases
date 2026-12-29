#include "wisp/shell/dotdock.hpp"

#include <gtest/gtest.h>

#include "wisp/base/json.hpp"
using namespace wisp;
using namespace wisp::shell::dotdock;
namespace {
constexpr int64_t now = 1000;
void queued(Session& s) {
    s.paired(true);
    ASSERT_TRUE(s.prepare("req-1", "Synthetic brief", now));
    ASSERT_TRUE(s.confirm(now));
    ASSERT_TRUE(s.accepted(202, R"({"request_id":"req-1","state":"queued"})", now));
}
Value card(std::string kind = "reply", std::string privacy = "private") {
    return Value(Map{
        {"id", "card-1"},
        {"request_id", "req-1"},
        {"kind", kind},
        {"privacy", privacy},
        {"title", "Synthetic"},
        {"spoken", "Text stays available if TTS fails"},
        {"created_at", utc_string(now)},
        {"expires_at", utc_string(now + 120)},
        {"blocks",
         List{Value(Map{{"kind", "text"}, {"label", "Demo"}, {"value", "No personal data"}})}}});
}
std::string batch(Value c) {
    return to_json(
        Value(Map{{"version", 1}, {"next_cursor", "opaque"}, {"items", List{std::move(c)}}}));
}
}  // namespace
TEST(DotDock, UnpairedCannotPrepare) {
    Session s;
    EXPECT_FALSE(s.prepare("x", "text", now));
    EXPECT_EQ(s.state(), State::Unpaired);
}
TEST(DotDock, ConfirmationRequiredAndWireShape) {
    Session s;
    s.paired(true);
    ASSERT_TRUE(s.prepare("req-1", "Synthetic", now));
    EXPECT_EQ(s.state(), State::Confirm);
    EXPECT_FALSE(s.accepted(202, "{}", now));
    auto r = s.confirm(now);
    ASSERT_TRUE(r);
    auto v = from_json(r.value());
    ASSERT_TRUE(v);
    EXPECT_EQ(v.value().find("operation")->as_string(), "today_brief");
    EXPECT_TRUE(v.value().find("owner_confirmed")->as_bool());
    EXPECT_FALSE(v.value().find("device_id"));
}
TEST(DotDock, BadRequestAndClock) {
    Session s;
    s.paired(true);
    EXPECT_FALSE(s.prepare("../id", "t", now));
    EXPECT_FALSE(s.prepare("id", std::string(1025, 'a'), now));
    EXPECT_FALSE(s.prepare("id", "t", 0));
}
TEST(DotDock, ConfirmationExpires) {
    Session s;
    s.paired(true);
    ASSERT_TRUE(s.prepare("id", "t", now));
    EXPECT_FALSE(s.confirm(now + 61));
}
TEST(DotDock, WrongAcceptanceCannotLookQueued) {
    Session s;
    s.paired(true);
    ASSERT_TRUE(s.prepare("id", "t", now));
    ASSERT_TRUE(s.confirm(now));
    EXPECT_FALSE(s.accepted(200, "{}", now));
    EXPECT_EQ(s.state(), State::Failed);
}
TEST(DotDock, RequestCorrelationOnAcceptance) {
    Session s;
    s.paired(true);
    ASSERT_TRUE(s.prepare("id", "t", now));
    ASSERT_TRUE(s.confirm(now));
    EXPECT_FALSE(s.accepted(202, R"({"request_id":"wrong","state":"queued"})", now));
}
TEST(DotDock, ReplyHiddenUntilPhysicalReveal) {
    Session s;
    queued(s);
    ASSERT_TRUE(s.inbox(batch(card()), now));
    EXPECT_EQ(s.state(), State::Ready);
    EXPECT_EQ(s.visible(now), nullptr);
    s.reveal(now);
    ASSERT_NE(s.visible(now), nullptr);
    EXPECT_EQ(s.visible(now + 30), nullptr);
    s.lock();
    EXPECT_EQ(s.visible(now), nullptr);
}
TEST(DotDock, GlanceCanDisplay) {
    Session s;
    queued(s);
    ASSERT_TRUE(s.inbox(batch(card("card", "glance")), now));
    EXPECT_NE(s.visible(now), nullptr);
}
TEST(DotDock, DuplicateIsAckedWithoutRevealing) {
    Session s;
    queued(s);
    auto b = batch(card());
    auto a = s.inbox(b, now);
    ASSERT_TRUE(a);
    ASSERT_EQ(a.value().size(), 1u);
    s.lock();
    auto d = s.inbox(b, now);
    ASSERT_TRUE(d);
    EXPECT_EQ(d.value().size(), 1u);
    EXPECT_EQ(s.visible(now), nullptr);
}
TEST(DotDock, UnrelatedRequestIgnored) {
    Session s;
    queued(s);
    auto c = card().as_map();
    c["request_id"] = "other";
    auto r = s.inbox(batch(Value(c)), now);
    ASSERT_TRUE(r);
    EXPECT_TRUE(r.value().empty());
    EXPECT_EQ(s.state(), State::Queued);
}
TEST(DotDock, ExpiredAndOldCardDoNotComplete) {
    Session s;
    queued(s);
    auto c = card().as_map();
    c["created_at"] = utc_string(now - 10);
    c["expires_at"] = utc_string(now - 1);
    ASSERT_TRUE(s.inbox(batch(Value(c)), now));
    EXPECT_EQ(s.state(), State::Queued);
}
TEST(DotDock, NoFakeProgressOnTimeout) {
    Session s;
    queued(s);
    s.tick(now + 60);
    EXPECT_EQ(s.state(), State::Failed);
    ASSERT_TRUE(s.inbox(batch(card()), now + 61));
    EXPECT_EQ(s.state(), State::Failed);
}
TEST(DotDock, OfflineDoesNotFallback) {
    Session s;
    queued(s);
    s.offline();
    EXPECT_EQ(s.state(), State::Failed);
    EXPECT_EQ(s.visible(now), nullptr);
}
TEST(DotDock, RebootDiscardsPrivateSession) {
    Session s;
    queued(s);
    ASSERT_TRUE(s.inbox(batch(card()), now));
    s.reveal(now);
    Session rebooted;
    EXPECT_EQ(rebooted.state(), State::Unpaired);
    EXPECT_EQ(rebooted.visible(now), nullptr);
    EXPECT_TRUE(rebooted.cursor().empty());
}
TEST(DotDock, TtsFailureLeavesText) {
    Session s;
    queued(s);
    ASSERT_TRUE(s.inbox(batch(card()), now));
    s.reveal(now);
    s.speech_failed();
    EXPECT_TRUE(s.text_only());
    EXPECT_NE(s.visible(now), nullptr);
}
TEST(DotDock, ApprovalStaysOnPhone) {
    Session s;
    queued(s);
    ASSERT_TRUE(s.inbox(batch(card("approval_required")), now));
    EXPECT_EQ(s.state(), State::Approval);
    EXPECT_EQ(s.visible(now), nullptr);
}
TEST(DotDock, ErrorIsFailure) {
    Session s;
    queued(s);
    ASSERT_TRUE(s.inbox(batch(card("error")), now));
    EXPECT_EQ(s.state(), State::Failed);
}
TEST(DotDock, CardExpires) {
    Session s;
    queued(s);
    ASSERT_TRUE(s.inbox(batch(card()), now));
    s.tick(now + 120);
    EXPECT_EQ(s.state(), State::Expired);
    EXPECT_EQ(s.visible(now + 120), nullptr);
}
TEST(DotDock, UnknownExecutableBlockRejectedAtomically) {
    Session s;
    queued(s);
    auto c = card().as_map();
    c["blocks"] = List{Value(Map{{"kind", "lua"}, {"value", "device.erase()"}})};
    EXPECT_FALSE(s.inbox(batch(Value(c)), now));
    EXPECT_EQ(s.state(), State::Queued);
    EXPECT_TRUE(s.cursor().empty());
}
TEST(DotDock, OversizeInboxAndWrongVersion) {
    Session s;
    queued(s);
    EXPECT_FALSE(s.inbox(std::string(16385, 'x'), now));
    EXPECT_FALSE(s.inbox(R"({"version":2,"items":[]})", now));
}
TEST(DotDock, MalformedBatchDoesNotAdvanceCursor) {
    Session s;
    queued(s);
    EXPECT_FALSE(s.inbox(R"({"version":1,"next_cursor":"bad","items":[{}]})", now));
    EXPECT_TRUE(s.cursor().empty());
}
TEST(DotDock, BusyAndRateLimited) {
    Session s;
    queued(s);
    EXPECT_FALSE(s.prepare("req-2", "text", now));
    s.offline();
    EXPECT_FALSE(s.prepare("req-2", "text", now + 1));
    EXPECT_TRUE(s.prepare("req-2", "text", now + 10));
}

TEST(DotDock, RelayUtcWireFormat) {
    EXPECT_EQ(utc_string(1797984000), "2026-12-23T00:00:00.000Z");
    EXPECT_EQ(utc_epoch("2026-12-23T00:00:00.000Z"), 1797984000);
    EXPECT_EQ(utc_epoch("2026-02-30T00:00:00.000Z"), 0);
    EXPECT_EQ(utc_epoch("2026-12-23T25:00:00.000Z"), 0);
}
#include "wisp/shell/dotdock_transport.hpp"
namespace {
struct FakeRelay : net::HttpClient {
    int calls = 0;
    net::HttpClientRequest last;
    net::HttpClientResponse response{.status = 202,
                                     .body = R"({"request_id":"req-1","state":"queued"})"};
    net::HttpClientResponse request(const net::HttpClientRequest& req) override {
        ++calls;
        last = req;
        return response;
    }
};
}  // namespace
TEST(DotDockTransport, ConfirmedPostHeadersAndNoIdentitySpoof) {
    FakeRelay h;
    Relay relay(h, {"https://synthetic.invalid", "site-synthetic", "device-synthetic"});
    Session s;
    s.paired(true);
    ASSERT_TRUE(s.prepare("req-1", "Synthetic", now));
    auto body = s.confirm(now);
    ASSERT_TRUE(body);
    auto reply = relay.submit(body.value());
    ASSERT_TRUE(reply);
    ASSERT_TRUE(s.accepted(202, reply.value(), now));
    EXPECT_EQ(h.calls, 1);
    EXPECT_EQ(h.last.url, "https://synthetic.invalid/api/device/requests");
    EXPECT_EQ(h.last.headers[0].first, "OAI-Sites-Authorization");
    EXPECT_EQ(h.last.headers[1].first, "Authorization");
    EXPECT_EQ(h.last.max_response_bytes, 16384u);
}
TEST(DotDockTransport, PlaintextAndHeaderInjectionRefusedBeforeIo) {
    FakeRelay h;
    Relay a(h, {"http://synthetic.invalid", "s", "d"});
    EXPECT_FALSE(a.poll(""));
    Relay b(h, {"https://synthetic.invalid", "s\r\nInjected: yes", "d"});
    EXPECT_FALSE(b.poll(""));
    EXPECT_EQ(h.calls, 0);
}
TEST(DotDockTransport, RedirectAndAuthFailureDoNotRetry) {
    FakeRelay h;
    Relay relay(h, {"https://synthetic.invalid", "s", "d"});
    h.response.status = 302;
    EXPECT_FALSE(relay.poll(""));
    EXPECT_EQ(h.calls, 1);
    h.response.status = 401;
    EXPECT_FALSE(relay.poll(""));
    EXPECT_EQ(h.calls, 2);
}
TEST(DotDockTransport, UnconfirmedAndUnsupportedNeverLeaveDevice) {
    FakeRelay h;
    Relay relay(h, {"https://synthetic.invalid", "s", "d"});
    EXPECT_FALSE(relay.submit(R"({"owner_confirmed":false,"operation":"today_brief"})"));
    EXPECT_FALSE(relay.submit(R"({"owner_confirmed":true,"operation":"run_lua"})"));
    EXPECT_EQ(h.calls, 0);
}
TEST(DotDockTransport, PollCursorEscapesAndAckIsIdempotent) {
    FakeRelay h;
    h.response.status = 200;
    Relay relay(h, {"https://synthetic.invalid", "s", "d"});
    ASSERT_TRUE(relay.poll("x&admin=1"));
    EXPECT_EQ(h.last.url, "https://synthetic.invalid/api/device/inbox?after=x%26admin%3D1");
    EXPECT_TRUE(relay.ack({"card-1"}));
    EXPECT_TRUE(relay.ack({"card-1"}));
    EXPECT_EQ(h.calls, 3);
}
