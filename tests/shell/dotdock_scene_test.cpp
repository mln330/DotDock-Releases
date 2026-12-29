#include "wisp/shell/dotdock_scene.hpp"

#include <gtest/gtest.h>

#include "wisp/base/json.hpp"
#include "wisp/shell/dotdock_fixture.hpp"
using namespace wisp;
using namespace wisp::shell::dotdock;
TEST(DotDockScene, ComposesNovelMaterialPlanner) {
    auto result = validate_scene(fixture::scene);
    ASSERT_TRUE(result);
    EXPECT_NE(result.value().find("root"), nullptr);
}
TEST(DotDockScene, RejectsUnknownVersion) {
    EXPECT_FALSE(validate_scene(R"({"version":2,"view_id":"demo","title":"Demo","nodes":[]})"));
}
TEST(DotDockScene, RejectsRemoteExecutableAndUnknownFields) {
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"demo","title":"Demo","nodes":[{"type":"text","text":"Safe","lua":"erase"}]
})"));
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"demo","title":"Demo","nodes":[{"type":"html","text":"<script>"}]})"));
}
TEST(DotDockScene, RejectsExternalActionsAndUrls) {
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"demo","title":"Demo","nodes":[{"type":"button","label":"Send","action":"send-email","details":"Safe"}]})"));
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"demo","title":"Demo","nodes":[{"type":"text","text":"https://private.invalid"}]})"));
}
TEST(DotDockScene, RejectsOverflowAndInvalidChart) {
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"demo","title":"Demo","nodes":[{"type":"progress","label":"Overflow","value":4294967296,"max":100}]})"));
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"demo","title":"Demo","nodes":[{"type":"chart","label":"Bad","points":[101]}]})"));
}
TEST(DotDockScene, RestrictsGridToPortraitSafeColumns) {
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"demo","title":"Demo","nodes":[{"type":"grid","columns":50,"children":[{"type":"text","text":"Bad"}]}]})"));
}
TEST(DotDockScene, BoundedPayloadAndEmptyDocument) {
    EXPECT_FALSE(validate_scene(std::string(8193, 'x')));
    EXPECT_FALSE(validate_scene("{}"));
}
TEST(DotDockScene, AcceptsLocalDetailsAndNumericMetrics) {
    EXPECT_TRUE(validate_scene(
        R"({"version":1,"view_id":"example","title":"Novel view","nodes":[{"type":"metric","label":"Size","value":42,"unit":"mm"},{"type":"button","label":"Details","action":"toggle-details","details":[{"type":"text","text":"A local explanation"}]}]})"));
}
TEST(DotDockScene, RejectsControlText) {
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"demo","title":"Demo","nodes":[{"type":"text","text":"hidden\u0001control"}]})"));
}
TEST(DotDockScene, RejectsTooManyAndDeepNodes) {
    List nodes;
    for (int i = 0; i < 9; i++) nodes.emplace_back(Map{{"type", "text"}, {"text", "Too many"}});
    EXPECT_FALSE(validate_scene(to_json(
        Value(Map{{"version", 1}, {"view_id", "demo"}, {"title", "Demo"}, {"nodes", nodes}}))));
    Value node(Map{{"type", "text"}, {"text", "Deep"}});
    for (int i = 0; i < 6; i++)
        node = Value(Map{{"type", "card"}, {"title", "Nested"}, {"children", List{node}}});
    EXPECT_FALSE(validate_scene(to_json(Value(
        Map{{"version", 1}, {"view_id", "demo"}, {"title", "Demo"}, {"nodes", List{node}}}))));
}
#include "support/fake_devices.hpp"
#include "support/lvgl_probe.hpp"
#include "wisp/ui/ui_runtime.hpp"
namespace {
lv_obj_t* find_label(lv_obj_t* parent, const std::string& value) {
    if (lv_obj_check_type(parent, &lv_label_class) && value == lv_label_get_text(parent))
        return parent;
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); ++i)
        if (auto* result = find_label(lv_obj_get_child(parent, i), value)) return result;
    return nullptr;
}
class DotDockSceneUi : public ::testing::Test {
protected:
    void SetUp() override {
        display = std::make_shared<wisp::test::FakeDisplay>("display.main", 320, 480);
        ui = std::make_unique<wisp::ui::UiRuntime>(display, nullptr);
        ASSERT_TRUE(ui->start());
    }
    void TearDown() override { ui->stop(); }
    void on_ui(const std::function<void()>& fn) { wisp::test::run_on_ui_blocking(ui.get(), fn); }
    std::shared_ptr<wisp::test::FakeDisplay> display;
    std::unique_ptr<wisp::ui::UiRuntime> ui;
};
}  // namespace
TEST_F(DotDockSceneUi, RendersMetricsAndRealLocalDetailsClick) {
    SceneView view;
    ASSERT_TRUE(view.load(fixture::scene));
    EXPECT_EQ(view.title(), "SAMPLE: Material planner");
    on_ui([&] {
        auto* root = lv_screen_active();
        view.render(root);
        lv_obj_update_layout(root);
        ASSERT_NE(find_label(root, "380 g"), nullptr);
        auto* label = find_label(root, "Show refill notes");
        ASSERT_NE(label, nullptr);
        auto* details = find_label(
            root, "Sample plan: refill PLA on Friday. Check spool labels before your next print.");
        ASSERT_NE(details, nullptr);
        EXPECT_TRUE(
            lv_obj_has_flag(lv_obj_get_parent(lv_obj_get_parent(details)), LV_OBJ_FLAG_HIDDEN));
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, nullptr);
        EXPECT_FALSE(
            lv_obj_has_flag(lv_obj_get_parent(lv_obj_get_parent(details)), LV_OBJ_FLAG_HIDDEN));
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, nullptr);
        EXPECT_TRUE(
            lv_obj_has_flag(lv_obj_get_parent(lv_obj_get_parent(details)), LV_OBJ_FLAG_HIDDEN));
        view.detach();
        EXPECT_FALSE(view.toggle("node-7"));
    });
}
TEST_F(DotDockSceneUi, InvalidSpecRendersSafeFallback) {
    SceneView view;
    ASSERT_FALSE(view.load("{}"));
    on_ui([&] {
        view.render(lv_screen_active());
        EXPECT_NE(find_label(lv_screen_active(), "This view could not be opened."), nullptr);
    });
}

TEST(DotDockScene, AcceptsFiniteDecimalMetricAndRejectsLegacyDetailsString) {
    EXPECT_TRUE(validate_scene(
        R"({"version":1,"view_id":"sample-decimal","title":"SAMPLE: Decimal","nodes":[{"type":"metric","label":"Pilot","value":4.2,"unit":"mm"}]})"));
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"sample-legacy","title":"SAMPLE: Legacy","nodes":[{"type":"button","label":"Details","action":"toggle-details","details":"old string"}]})"));
    EXPECT_FALSE(validate_scene(
        R"({"version":1,"view_id":"sample-huge","title":"SAMPLE: Huge","nodes":[{"type":"metric","label":"Huge","value":10000000000}]})"));
}
