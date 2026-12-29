#include "shell/shell_fixture.hpp"
#include "wisp/shell/conversation.hpp"
class DotDockVoiceTest : public wisp::test::ShellFixture {};
TEST_F(DotDockVoiceTest, UnpairedVoiceTextNeverCallsLocalModel) {
    start();
    auto result = conv->voice_text("Synthetic private question");
    EXPECT_FALSE(result);
    EXPECT_EQ(requests(wisp::test::kLlmPath), 0u);
    EXPECT_EQ(requests(wisp::test::kAsrPath), 0u);
    EXPECT_FALSE(conv->current().running);
}
TEST_F(DotDockVoiceTest, HoldDoesNotCaptureWithoutPairing) {
    start();
    conv->hold_begin();
    conv->hold_end();
    EXPECT_FALSE(conv->holding());
    EXPECT_EQ(requests(wisp::test::kAsrPath), 0u);
    EXPECT_EQ(requests(wisp::test::kLlmPath), 0u);
}
