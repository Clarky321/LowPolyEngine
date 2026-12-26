#include "EditorPixels.hpp"

#include "application/EditorShell.hpp"
#include "application/ShellLayout.hpp"

#include "engine/app/Application.hpp"
#include "engine/core/Image.hpp"

#include <catch2/catch_test_macros.hpp>

#include <Raven.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::uint64_t kFrames = 14;

editor::EditorOptions projectOptions()
{
    editor::EditorOptions options;
    options.project = "tests/projects/lighthouses";
    return options;
}

engine::app::ApplicationDesc description()
{
    engine::app::ApplicationDesc desc{
        .window = {.title = "lpe editor WorldGen GPU test", .width = 1280, .height = 760},
        .maxFrames = kFrames,
    };
    desc.ui = engine::ui::UiDesc{.layoutXml = std::string(editor::layouts::shell()),
                                 .layoutName = std::string(editor::layouts::kShellName)};
    return desc;
}

struct Frame {
    engine::render::ResourceCounts resources;
    std::uint64_t worldUpdates = 0;
    std::uint64_t seed = 0;
    engine::math::Vec3 camera{0.0F};
};

class WorldGenProbe final : public engine::app::Application {
public:
    explicit WorldGenProbe(std::array<std::filesystem::path, 4> screenshots)
        : screenshots_(std::move(screenshots))
    {
    }

    std::optional<engine::core::Error> start(engine::app::AppContext& context) override
    {
        window_ = context.ui()->mainWindow();
        Rset_animations_enabled(R_FALSE);
        return shell_.start(context);
    }

    void update(engine::app::AppContext& context, const engine::core::FrameTime& time) override
    {
        switch (time.frameIndex) {
        case 2:
            click("worldgen-show");
            break;
        case 3: {
            const Rid input = Rwidget_find(window_, "worldgen-seed");
            Rwidget_focus(input);
            Rtext_input_select_all(input);
            Rhost_inject_text(window_, '4');
            Rhost_inject_text(window_, '2');
            break;
        }
        case 5:
            click("worldgen-regenerate");
            break;
        case 7:
        case 11:
            click("editor-undo");
            break;
        case 9:
        case 13:
            click("editor-redo");
            break;
        default:
            break;
        }
        const engine::core::FrameTime frozen{.deltaSeconds = 0.0,
                                             .rawDeltaSeconds = time.rawDeltaSeconds,
                                             .elapsedSeconds = 0.0,
                                             .frameIndex = time.frameIndex};
        shell_.update(context, frozen);
        frames.push_back({context.renderer().resourceCounts(), shell_.world()->worldUpdates(),
                          shell_.document()->worldSettings().seed,
                          shell_.world()->camera().position});
        if (time.frameIndex == 4) {
            context.requestScreenshot(screenshots_[0]);
        } else if (time.frameIndex == 5) {
            context.requestScreenshot(screenshots_[1]);
        } else if (time.frameIndex == 7) {
            context.requestScreenshot(screenshots_[2]);
        } else if (time.frameIndex == 9) {
            context.requestScreenshot(screenshots_[3]);
        }
    }

    void render(engine::app::AppContext& context) override { shell_.render(context); }

    void stop(engine::app::AppContext& context) override
    {
        shell_.stop(context);
        released = context.renderer().resourceCounts();
    }

    [[nodiscard]] const std::vector<editor::ShellArea>& areas() const { return shell_.areas(); }

    std::vector<Frame> frames;
    engine::render::ResourceCounts released;

private:
    void click(const char* name)
    {
        const Rid widget = Rwidget_find(window_, name);
        CHECK(widget != R_INVALID_ID);
        if (widget == R_INVALID_ID) {
            return;
        }
        CHECK(Rwidget_is_enabled(widget) != R_FALSE);
        float x = 0.0F;
        float y = 0.0F;
        float width = 0.0F;
        float height = 0.0F;
        Rwidget_get_rect(widget, &x, &y, &width, &height);
        const float scale = Rwindow_get_scale(window_);
        const int px = static_cast<int>(std::lround((x + width * 0.5F) * scale));
        const int py = static_cast<int>(std::lround((y + height * 0.5F) * scale));
        Rhost_inject_mouse_move(window_, px, py, 0);
        Rhost_inject_mouse_button(window_, px, py, R_MOUSE_LEFT, R_TRUE, 0);
        Rhost_inject_mouse_button(window_, px, py, R_MOUSE_LEFT, R_FALSE, 0);
    }

    editor::EditorShell shell_{projectOptions()};
    std::array<std::filesystem::path, 4> screenshots_;
    Rid window_ = R_INVALID_ID;
};

engine::core::Image readFrame(const std::filesystem::path& path)
{
    auto image = engine::core::readPng(path);
    REQUIRE(image.hasValue());
    return std::move(image).value();
}

int changedPixels(const engine::core::Image& first, const engine::core::Image& second,
                  const editor::ShellArea& viewport)
{
    REQUIRE(first.width == second.width);
    REQUIRE(first.height == second.height);
    REQUIRE(viewport.width > 4);
    REQUIRE(viewport.height > 4);
    int changed = 0;
    for (int y = viewport.y + 2; y < viewport.y + viewport.height - 2; ++y) {
        for (int x = viewport.x + 2; x < viewport.x + viewport.width - 2; ++x) {
            changed += lpe_gpu_test::difference(lpe_gpu_test::pixelAt(first, x, y),
                                                lpe_gpu_test::pixelAt(second, x, y)) > 2
                           ? 1
                           : 0;
        }
    }
    return changed;
}

} // namespace

TEST_CASE("Raven WorldGen regenerates the viewport through apply, undo and redo",
          "[editor][worldgen][gpu]")
{
    const auto folder = std::filesystem::temp_directory_path() / "lpe_gpu_test";
    std::filesystem::create_directories(folder);
    const std::array screenshots{folder / "worldgen-draft.png", folder / "worldgen-applied.png",
                                 folder / "worldgen-undone.png", folder / "worldgen-redone.png"};
    for (const auto& file : screenshots) {
        std::filesystem::remove(file);
    }
    WorldGenProbe probe(screenshots);
    const auto result = engine::app::run(probe, description());
    REQUIRE(result.hasValue());
    CHECK(result.value().openGlErrors == 0);
    CHECK(result.value().ui.glErrors == 0);
    CHECK(result.value().ui.ravenErrors == 0);
    CHECK(result.value().ui.stateMismatches == 0);
    CHECK(result.value().ui.blocksAfterShutdown == 0);
    CHECK(result.value().failedScreenshots == 0);
    REQUIRE(probe.frames.size() == kFrames);
    CHECK(probe.frames[4].worldUpdates == 1);
    CHECK(probe.frames[4].seed == 1);
    CHECK(probe.frames[5].worldUpdates == 2);
    CHECK(probe.frames[5].seed == 42);
    for (const std::size_t frame : {7U, 11U}) {
        CHECK(probe.frames[frame].seed == 1);
        CHECK(probe.frames[frame].resources == probe.frames[4].resources);
    }
    for (const std::size_t frame : {9U, 13U}) {
        CHECK(probe.frames[frame].seed == 42);
        CHECK(probe.frames[frame].resources == probe.frames[5].resources);
    }
    const std::array<std::uint64_t, kFrames> updates{1, 1, 1, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6};
    for (std::size_t frame = 0; frame < updates.size(); ++frame) {
        CAPTURE(frame);
        CHECK(probe.frames[frame].worldUpdates == updates[frame]);
        CHECK(probe.frames[frame].resources.materials == probe.frames.front().resources.materials);
        CHECK(probe.frames[frame].camera == probe.frames.front().camera);
    }
    CHECK(probe.released == engine::render::ResourceCounts{});
    const auto& viewport = lpe_gpu_test::area(probe.areas(), "viewport");
    const auto draft = readFrame(screenshots[0]);
    const auto applied = readFrame(screenshots[1]);
    CHECK(changedPixels(draft, applied, viewport) > 1000);
    CHECK(changedPixels(draft, readFrame(screenshots[2]), viewport) == 0);
    CHECK(changedPixels(applied, readFrame(screenshots[3]), viewport) == 0);
}
