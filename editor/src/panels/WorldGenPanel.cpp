#include "WorldGenPanel.hpp"

#include "application/ShellLayout.hpp"
#include "editor/commands/WorldCommands.hpp"
#include "editor/document/EditorDocument.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <format>
#include <memory>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>

namespace editor {

namespace {

template <typename Callback>
void handle(Callback&& callback) noexcept
{
    try {
        callback();
    } catch (const std::exception& error) {
        engine::core::logError("editor", "WorldGen panel: {}", error.what());
    } catch (...) {
        engine::core::logError("editor", "WorldGen panel: unknown error");
    }
}

Rid append(Rid parent, Rid child)
{
    if (child != R_INVALID_ID && Rwidget_add_child(parent, child) != R_INVALID_ID) {
        return child;
    }
    if (child != R_INVALID_ID) {
        Rwidget_destroy(child);
    }
    return R_INVALID_ID;
}

} // namespace

std::optional<engine::core::Error> WorldGenPanel::attach(Rid window, EditorDocument* document)
{
    detach();
    if (document == nullptr) {
        return std::nullopt;
    }
    dock_ = Rwidget_find(window, "dock");
    show_ = Rwidget_find(window, "worldgen-show");
    const Rid inspector = Rwidget_find(window, "inspector");
    if (dock_ == R_INVALID_ID || show_ == R_INVALID_ID || inspector == R_INVALID_ID) {
        return engine::core::Error{"the shell layout has no docking controls for WorldGen"};
    }
    const auto xml = layouts::worldgen();
    panel_ = Rwidget_create_from_xml(xml.data(), xml.size());
    if (panel_ == R_INVALID_ID) {
        return engine::core::Error{"cannot create the WorldGen panel"};
    }
    model_.emplace(document->worldSettings());
    seed_ = Rwidget_find(panel_, "worldgen-seed");
    regenerate_ = Rwidget_find(panel_, "worldgen-regenerate");
    revert_ = Rwidget_find(panel_, "worldgen-revert");
    defaults_ = Rwidget_find(panel_, "worldgen-defaults");
    problem_ = Rwidget_find(panel_, "worldgen-problem");
    const Rid list = Rwidget_find(panel_, "worldgen-fields");
    if (seed_ == R_INVALID_ID || regenerate_ == R_INVALID_ID || revert_ == R_INVALID_ID ||
        defaults_ == R_INVALID_ID || problem_ == R_INVALID_ID || list == R_INVALID_ID ||
        !buildFields(list)) {
        detach();
        return engine::core::Error{"cannot build the WorldGen controls"};
    }

    Rdock_area_add_panel(dock_, panel_, "WorldGen", R_DOCK_TAB, inspector, 0.0F);
    Rdock_area_set_panel_closable(dock_, panel_, R_FALSE);
    Rdock_area_show_panel(dock_, inspector);
    document_ = document;
    for (const Rid button : {show_, regenerate_, revert_, defaults_}) {
        Rbutton_set_clicked_callback(button, &WorldGenPanel::onButton, this);
    }
    Rwidget_set_enabled(show_, R_TRUE);
    Rtext_input_set_changed_callback(seed_, &WorldGenPanel::onSeed, this);
    showDraft();
    refresh();
    return std::nullopt;
}

bool WorldGenPanel::buildFields(Rid list)
{
    using namespace engine::worldgen;
    for (const PanelGroup& group : model_->groups()) {
        const Rid expander = append(list, Rwidget_create(R_WIDGET_EXPANDER));
        if (expander == R_INVALID_ID) {
            return false;
        }
        Rexpander_set_title(expander, group.title.c_str());
        Rexpander_set_expanded(expander, group.prefix == "islands" ? R_TRUE : R_FALSE);
        const std::string groupName = "worldgen-group-" + group.prefix;
        Rwidget_set_name(expander, groupName.c_str());
        const Rid fields = append(expander, Rwidget_create(R_WIDGET_VBOX));
        if (fields == R_INVALID_ID) {
            return false;
        }
        Rpanel_set_spacing(fields, 3.0F);
        Rslot_set_padding(fields, 5.0F, 4.0F, 5.0F, 4.0F);
        for (const SettingsField& field : group.fields) {
            const auto label = fieldLabel(group, field);
            const bool checkbox = std::holds_alternative<bool*>(field.value);
            if (!checkbox) {
                const Rid text = append(fields, Rlabel_create(label.c_str()));
                if (text == R_INVALID_ID) {
                    return false;
                }
                Rlabel_set_wrap(text, R_TRUE);
            }
            const Rid widget = append(fields, checkbox ? Rcheckbox_create(label.c_str())
                                                       : Rwidget_create(R_WIDGET_SPIN_BOX));
            if (widget == R_INVALID_ID) {
                return false;
            }
            const auto name = std::format("worldgen-{}", field.path);
            Rwidget_set_name(widget, name.c_str());
            const auto tooltip = std::format("{} ({} to {}, default {})", field.path, field.min,
                                             field.max, field.defaultValue);
            Rwidget_set_tooltip(widget, tooltip.c_str());
            if (checkbox) {
                Rcheckbox_set_changed_callback(widget, &WorldGenPanel::onCheckbox, this);
            } else {
                const bool integer = std::holds_alternative<int*>(field.value);
                Rspin_box_set_range(widget, field.min, field.max);
                Rspin_box_set_decimals(widget, integer ? 0 : 6);
                Rspin_box_set_step(
                    widget, integer ? 1.0 : std::max(0.0001, (field.max - field.min) / 400.0));
                Rspin_box_set_changed_callback(widget, &WorldGenPanel::onNumber, this);
            }
            controls_.push_back({widget, field});
        }
    }
    return true;
}

void WorldGenPanel::detach() noexcept
{
    if (show_ != R_INVALID_ID && Rwidget_is_valid(show_) != R_FALSE) {
        Rbutton_set_clicked_callback(show_, nullptr, nullptr);
        Rwidget_set_enabled(show_, R_FALSE);
    }
    if (panel_ != R_INVALID_ID && Rwidget_is_valid(panel_) != R_FALSE) {
        Rwidget_destroy(panel_);
    }
    panel_ = dock_ = show_ = seed_ = regenerate_ = revert_ = defaults_ = problem_ = R_INVALID_ID;
    controls_.clear();
    model_.reset();
    document_ = nullptr;
    commandProblem_.clear();
    worldProblem_.clear();
}

void WorldGenPanel::update(std::string_view worldProblem)
{
    if (!model_) {
        return;
    }
    const bool changed = model_->followApplied(document_->worldSettings());
    if (changed) {
        commandProblem_.clear();
        showDraft();
    }
    if (changed || worldProblem_ != worldProblem) {
        worldProblem_ = worldProblem;
        refresh();
    }
}

void WorldGenPanel::onButton(Rid widget, void* user) noexcept
{
    handle([&] { static_cast<WorldGenPanel*>(user)->press(widget); });
}

void WorldGenPanel::onSeed(Rid /*widget*/, const char* text, void* user) noexcept
{
    handle([&] { static_cast<WorldGenPanel*>(user)->editSeed(text != nullptr ? text : ""); });
}

void WorldGenPanel::onNumber(Rid widget, double value, void* user) noexcept
{
    handle([&] { static_cast<WorldGenPanel*>(user)->editField(widget, value); });
}

void WorldGenPanel::onCheckbox(Rid widget, int checked, void* user) noexcept
{
    onNumber(widget, checked != R_FALSE ? 1.0 : 0.0, user);
}

void WorldGenPanel::press(Rid widget)
{
    if (widget == show_) {
        Rdock_area_show_panel(dock_, panel_);
        return;
    }
    commandProblem_.clear();
    if (widget == revert_) {
        model_->revert();
        showDraft();
    } else if (widget == defaults_) {
        model_->resetToDefaults();
        showDraft();
    } else if (widget == regenerate_ && seedValid_ && model_->hasChanges() && !model_->problem()) {
        if (auto error = document_->execute(std::make_unique<SetWorldSettings>(model_->draft()))) {
            commandProblem_ = std::move(error->message);
        } else {
            // Reflect the command before another event can reach this panel.
            model_->followApplied(document_->worldSettings());
        }
    }
    refresh();
}

void WorldGenPanel::editSeed(std::string_view text)
{
    if (showingDraft_) {
        return;
    }
    std::uint64_t parsed = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    seedValid_ = result.ec == std::errc{} && result.ptr == text.data() + text.size();
    if (seedValid_) {
        model_->draft().seed = parsed;
    }
    commandProblem_.clear();
    refresh();
}

void WorldGenPanel::editField(Rid widget, double value)
{
    if (showingDraft_ || !std::isfinite(value)) {
        return;
    }
    const auto control = std::ranges::find(controls_, widget, &Control::widget);
    if (control == controls_.end()) {
        return;
    }
    std::visit(
        [value](auto* field) {
            using Value = std::remove_pointer_t<decltype(field)>;
            if constexpr (std::is_same_v<Value, int>) {
                *field = static_cast<int>(std::round(value));
            } else {
                *field = static_cast<Value>(value);
            }
        },
        control->field.value);
    model_->clampDraft();
    commandProblem_.clear();
    refresh();
}

void WorldGenPanel::showDraft()
{
    const auto seed = std::to_string(model_->draft().seed);
    showingDraft_ = true;
    Rtext_input_set_text(seed_, seed.c_str());
    seedValid_ = true;
    for (const auto& control : controls_) {
        std::visit(
            [&](const auto* field) {
                if constexpr (std::is_same_v<std::remove_cvref_t<decltype(*field)>, bool>) {
                    Rcheckbox_set_checked(control.widget, *field ? R_TRUE : R_FALSE);
                } else {
                    Rspin_box_set_value(control.widget, static_cast<double>(*field));
                }
            },
            control.field.value);
    }
    showingDraft_ = false;
}

void WorldGenPanel::refresh()
{
    const auto invalid = model_->problem();
    const bool changed = model_->hasChanges();
    Rwidget_set_enabled(regenerate_, seedValid_ && changed && !invalid ? R_TRUE : R_FALSE);
    Rwidget_set_enabled(revert_, changed || !seedValid_ ? R_TRUE : R_FALSE);
    const char* message = worldProblem_.c_str();
    if (!seedValid_) {
        message = "Enter a whole number from 0 to 18446744073709551615.";
    } else if (invalid) {
        message = invalid->c_str();
    } else if (!commandProblem_.empty()) {
        message = commandProblem_.c_str();
    }
    Rlabel_set_text(problem_, message);
    Rwidget_set_visibility(problem_, *message == '\0' ? R_COLLAPSED : R_VISIBLE);
}

} // namespace editor
