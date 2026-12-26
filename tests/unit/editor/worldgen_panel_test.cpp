#include "../ui/RavenSession.hpp"
#include "DocumentTestSupport.hpp"

#include "application/ShellLayout.hpp"
#include "panels/WorldGenPanel.hpp"

#include "engine/core/Uuid.hpp"
#include "engine/project/Project.hpp"
#include "engine/worldgen/WorldGenSettings.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace {

struct Fixture {
    explicit Fixture(engine::project::Project project = lpe_test::memoryProject(),
                     bool withDocument = true)
        : document(std::move(project))
    {
        REQUIRE(session.started());
        window = lpe_test::createHostWindow(editor::layouts::shell(), 1280, 760);
        REQUIRE(window != R_INVALID_ID);
        const auto attached = panel.attach(window, withDocument ? &document : nullptr);
        INFO((attached ? attached->message : ""));
        REQUIRE_FALSE(attached);
        frame();
    }

    [[nodiscard]] Rid widget(const std::string& name) const
    {
        const Rid id = Rwidget_find(window, name.c_str());
        INFO(name);
        REQUIRE(id != R_INVALID_ID);
        return id;
    }

    [[nodiscard]] bool enabled(const char* name) const
    {
        return Rwidget_is_enabled(widget(name)) != R_FALSE;
    }

    void frame()
    {
        panel.update();
        Rdraw_frame();
        CHECK(lpe_test::RavenErrors::instance().count() == 0);
    }

    void click(const char* name)
    {
        lpe_test::clickWidget(window, widget(name));
        frame();
    }

    void type(std::string_view text) const
    {
        for (const char digit : text) {
            Rhost_inject_text(window,
                              static_cast<std::uint32_t>(static_cast<unsigned char>(digit)));
        }
    }

    void seed(std::string_view text)
    {
        const Rid input = widget("worldgen-seed");
        Rwidget_focus(input);
        Rtext_input_select_all(input);
        type(text);
        frame();
    }

    lpe_test::RavenSession session;
    editor::EditorDocument document;
    editor::WorldGenPanel panel;
    Rid window = R_INVALID_ID;
};

} // namespace

TEST_CASE("Raven exposes each WorldGen field and edits only the draft", "[editor][worldgen]")
{
    Fixture fixture;
    CHECK_FALSE(Rdock_area_is_panel_shown(fixture.widget("dock"), fixture.widget("worldgen")));
    fixture.click("worldgen-show");
    REQUIRE(Rdock_area_is_panel_shown(fixture.widget("dock"), fixture.widget("worldgen")));
    auto defaults = fixture.document.worldSettings();
    for (const auto& field : engine::worldgen::settingsFields(defaults)) {
        INFO(field.path);
        const auto group = field.path.substr(0, field.path.find('.'));
        const Rid expansion = fixture.widget("worldgen-group-" + std::string(group));
        Rexpander_set_expanded(expansion, R_TRUE);
        fixture.frame();
        const Rid control = fixture.widget("worldgen-" + std::string(field.path));
        const bool checkbox = std::holds_alternative<bool*>(field.value);
        REQUIRE(Rwidget_get_type(control) == (checkbox ? R_WIDGET_CHECKBOX : R_WIDGET_SPIN_BOX));
        Rwidget_focus(control);
        REQUIRE(Rwidget_is_focused(control) != R_FALSE);
        if (checkbox) {
            const int before = Rcheckbox_is_checked(control);
            lpe_test::pressKey(fixture.window, R_KEY_SPACE);
            CHECK(Rcheckbox_is_checked(control) != before);
        } else {
            double minimum = 0.0;
            double maximum = 0.0;
            Rspin_box_get_range(control, &minimum, &maximum, nullptr);
            CHECK(minimum == field.min);
            CHECK(maximum == field.max);
            const double before = Rspin_box_get_value(control);
            lpe_test::pressKey(fixture.window, before < maximum ? R_KEY_UP : R_KEY_DOWN);
            CHECK(Rspin_box_get_value(control) != before);
        }
        fixture.frame();
        CHECK(fixture.enabled("worldgen-revert"));
        fixture.click("worldgen-revert");
        CHECK_FALSE(fixture.enabled("worldgen-revert"));
        Rexpander_set_expanded(expansion, R_FALSE);
        CHECK(fixture.document.version() == 0);
        CHECK(fixture.document.worldSettings() == defaults);
    }

    Rhost_window_set_size(fixture.window, 1280, 760, 1.5F);
    fixture.frame();
    float panelX = 0.0F;
    float panelWidth = 0.0F;
    Rwidget_get_rect(fixture.widget("worldgen"), &panelX, nullptr, &panelWidth, nullptr);
    REQUIRE(panelWidth > 0.0F);
    float rightOfPrevious = panelX;
    for (const char* button : {"worldgen-revert", "worldgen-defaults"}) {
        float x = 0.0F;
        float width = 0.0F;
        Rwidget_get_rect(fixture.widget(button), &x, nullptr, &width, nullptr);
        CHECK(width > 0.0F);
        CHECK(x >= rightOfPrevious);
        CHECK(x + width <= panelX + panelWidth);
        rightOfPrevious = x + width;
    }
}

TEST_CASE("Raven WorldGen validates combinations and keeps a full-width seed in the project",
          "[editor][worldgen]")
{
    const lpe_test::TempProject folder("lpe_editor_worldgen_save");
    auto created =
        engine::project::createProject(folder.root(), "WorldGen", engine::core::UuidGenerator{41});
    REQUIRE(created.hasValue());
    Fixture fixture(std::move(created).value());
    const auto original = fixture.document.worldSettings();
    fixture.click("worldgen-show");

    lpe_test::clickWidget(fixture.window, fixture.widget("worldgen-islands.altitude.min"));
    fixture.type("120");
    lpe_test::pressKey(fixture.window, R_KEY_ENTER);
    fixture.frame();
    CHECK_FALSE(fixture.enabled("worldgen-regenerate"));
    CHECK(Rwidget_get_visibility(fixture.widget("worldgen-problem")) == R_VISIBLE);
    fixture.click("worldgen-regenerate");
    CHECK(fixture.document.version() == 0);
    fixture.click("worldgen-defaults");
    CHECK(Rwidget_get_visibility(fixture.widget("worldgen-problem")) == R_COLLAPSED);

    fixture.seed("18446744073709551616");
    CHECK_FALSE(fixture.enabled("worldgen-regenerate"));
    CHECK(fixture.enabled("worldgen-revert"));
    fixture.seed("18446744073709551615");
    CHECK(fixture.enabled("worldgen-regenerate"));
    CHECK(fixture.document.worldSettings() == original);
    fixture.click("worldgen-regenerate");
    CHECK(fixture.document.worldSettings().seed == std::numeric_limits<std::uint64_t>::max());
    CHECK(fixture.document.version() == 1);
    CHECK(fixture.document.isDirty());
    REQUIRE(fixture.document.save().hasValue());
    const auto loaded =
        engine::project::openProject(folder.root(), engine::core::UuidGenerator{42});
    REQUIRE(loaded.hasValue());
    CHECK(loaded.value().project.worldSettings == fixture.document.worldSettings());

    REQUIRE_FALSE(fixture.document.undo());
    fixture.frame();
    CHECK(fixture.document.worldSettings() == original);
    CHECK(std::string_view(Rtext_input_get_text(fixture.widget("worldgen-seed"))) ==
          std::to_string(original.seed));
    REQUIRE_FALSE(fixture.document.redo());
    fixture.frame();
    CHECK(std::string_view(Rtext_input_get_text(fixture.widget("worldgen-seed"))) ==
          "18446744073709551615");
    CHECK_FALSE(fixture.document.isDirty());
}

TEST_CASE("Raven leaves WorldGen disabled until a project is open", "[editor][worldgen]")
{
    Fixture fixture(lpe_test::memoryProject(), false);
    CHECK_FALSE(fixture.enabled("worldgen-show"));
    CHECK(Rwidget_find(fixture.window, "worldgen") == R_INVALID_ID);
}
