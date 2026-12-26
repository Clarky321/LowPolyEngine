#pragma once

#include "engine/core/Result.hpp"
#include "engine/worldgen/WorldGenPanel.hpp"

#include <Raven.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace editor {

class EditorDocument;

class WorldGenPanel {
public:
    WorldGenPanel() = default;
    WorldGenPanel(const WorldGenPanel&) = delete;
    WorldGenPanel& operator=(const WorldGenPanel&) = delete;
    ~WorldGenPanel() { detach(); }

    [[nodiscard]] std::optional<engine::core::Error> attach(Rid window, EditorDocument* document);
    void detach() noexcept;
    void update(std::string_view worldProblem = {});

private:
    struct Control {
        Rid widget = R_INVALID_ID;
        engine::worldgen::SettingsField field;
    };

    static void onButton(Rid widget, void* user) noexcept;
    static void onSeed(Rid widget, const char* text, void* user) noexcept;
    static void onNumber(Rid widget, double value, void* user) noexcept;
    static void onCheckbox(Rid widget, int checked, void* user) noexcept;

    bool buildFields(Rid list);
    void press(Rid widget);
    void editSeed(std::string_view text);
    void editField(Rid widget, double value);
    void showDraft();
    void refresh();

    EditorDocument* document_ = nullptr;
    std::optional<engine::worldgen::WorldGenPanel> model_;
    std::vector<Control> controls_;
    Rid panel_ = R_INVALID_ID;
    Rid dock_ = R_INVALID_ID;
    Rid show_ = R_INVALID_ID;
    Rid seed_ = R_INVALID_ID;
    Rid regenerate_ = R_INVALID_ID;
    Rid revert_ = R_INVALID_ID;
    Rid defaults_ = R_INVALID_ID;
    Rid problem_ = R_INVALID_ID;
    bool seedValid_ = true;
    bool showingDraft_ = false;
    std::string commandProblem_;
    std::string worldProblem_;
};

} // namespace editor
