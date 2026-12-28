#include <ui/dispatch.hpp>
#include <ui/renderer_dialog.hpp>
#include <workbench/value_text.hpp>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::SettingValue;

namespace {

// usdview's limits for both kinds of numbers.
constexpr double lowest = std::numeric_limits<int>::min(), highest = std::numeric_limits<int>::max();

template<class... Each> struct Overloaded : Each... {
    using Each::operator()...;
};

// The shortest text for this float, in the form that the field takes.
std::string describe(float value) {
    std::array<char, 64> text{};
    const auto end = std::to_chars(text.data(), text.data() + text.size(), value, std::chars_format::fixed).ptr;
    return {text.data(), end};
}

std::string field_id(std::size_t field) { return "renderer-setting-" + std::to_string(field); }

} // namespace

RendererDialog::RendererDialog(authoring::Runtime& runtime, authoring::LoadedView view,
                               std::vector<workbench::RendererSetting> settings, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)), settings_(std::move(settings)),
      open_(runtime.state("renderer-dialog-open", false)) {
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        const auto id = "renderer_setting_" + std::to_string(i);
        const auto draft = [&] { return runtime.state(id + "_draft", take(runtime.text_edit_state(""))); };
        fields_.push_back(
            std::visit(Overloaded{[&](bool value) -> Field { return runtime.state(id, value); },
                                  [&](int value) -> Field { return Whole{runtime.state(id, double(value)), draft()}; },
                                  [&](float value) -> Field { return Real{runtime.state(id, value), draft()}; },
                                  [&](const std::string&) -> Field { return draft(); }},
                       settings_[i].value));
    }
    using Run = std::function<void(authoring::Change&)>;
    const auto command = [&](const char* id, const char* label, Run run) {
        view_.command(id, take(runtime.command(authoring::Command(id, label).run(std::move(run)))));
    };
    command("renderer.accept", "OK", [this](authoring::Change& change) {
        apply(change);
        change.set(open_, false);
    });
    command("renderer.cancel", "Cancel", [this](authoring::Change& change) { change.set(open_, false); });
    command("renderer.defaults", "Restore Defaults", [this](authoring::Change& change) {
        for (std::size_t i = 0; i < settings_.size(); ++i) write(change, i, settings_[i].initial);
    });
    command("renderer.apply", "Apply", [this](authoring::Change& change) { apply(change); });
    view_.bind("open", open_);
    view_.element("fields", [this] { return compose_fields(); });
}

authoring::Element RendererDialog::compose() const { return take(view_.compose()); }

authoring::Element RendererDialog::compose_fields() const {
    std::vector<authoring::Element> rows;
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        const auto name = workbench::one_line(settings_[i].name);
        authoring::Props node{.id = field_id(i)};
        rows.push_back(std::visit(
            Overloaded{[&](const kumihimo::Signal<bool>& value) {
                           return authoring::Checkbox(name, authoring::bind(value), {.node = node});
                       },
                       [&](const Whole& number) {
                           return authoring::NumberInput(name, authoring::bind(number.draft),
                                                         authoring::bind(number.value), {lowest, highest, 1},
                                                         {.node = node, .apply_on_blur = true});
                       },
                       [&](const Real& number) {
                           return authoring::NumberInput(name, authoring::bind(number.draft),
                                                         authoring::bind(number.value), {lowest, highest, 0.1},
                                                         {.node = node, .apply_on_blur = true});
                       },
                       [&](const Edit& text) {
                           return authoring::TextInput(name, authoring::bind(text),
                                                       {.node = node, .show_selection_details = false});
                       }},
            fields_[i]));
    }
    return authoring::Column(std::move(rows), {.id = "renderer-settings", .style = {.gap = 8.f}});
}

void RendererDialog::write(authoring::Change& change, std::size_t field, const SettingValue& value) {
    const auto text = [&](const Edit& draft, const std::string& to) {
        change.set(draft, take(runtime_.text_edit_state(to)));
    };
    std::visit(Overloaded{[&](const kumihimo::Signal<bool>& flag) { change.set(flag, std::get<bool>(value)); },
                          [&](const Whole& number) {
                              change.set(number.value, double(std::get<int>(value)));
                              text(number.draft, std::to_string(std::get<int>(value)));
                          },
                          [&](const Real& number) {
                              change.set(number.value, std::get<float>(value));
                              text(number.draft, describe(std::get<float>(value)));
                          },
                          [&](const Edit& draft) { text(draft, std::get<std::string>(value)); }},
               fields_[field]);
}

SettingValue RendererDialog::read(std::size_t field) const {
    return std::visit(
        Overloaded{[](const kumihimo::Signal<bool>& flag) -> SettingValue { return flag.read(); },
                   [](const Whole& number) -> SettingValue { return int(std::lround(number.value.read())); },
                   [](const Real& number) -> SettingValue { return number.value.read(); },
                   [](const Edit& draft) -> SettingValue { return draft.read().text; }},
        fields_[field]);
}

void RendererDialog::apply(authoring::Change& change) {
    workbench::SetRendererSettings command;
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        const auto value = read(i);
        if (value == settings_[i].value) continue;
        command.values.emplace_back(settings_[i].key, value);
        write(change, i, value); // As it was rounded to a whole number.
    }
    if (!command.values.empty()) submit_(std::move(command));
}

void RendererDialog::open(authoring::Change& change, const workbench::Workbench& workbench) {
    if (!workbench.renderer()) return;
    settings_ = workbench.renderer()->settings();
    for (std::size_t i = 0; i < settings_.size(); ++i) write(change, i, settings_[i].value);
    change.set(open_, true);
}

bool RendererDialog::show(const workbench::Workbench& workbench) {
    if (!open_.read() || !workbench.renderer()) return false;
    auto settings = workbench.renderer()->settings();
    if (settings == settings_) return false;
    take(runtime_.update([&](authoring::Change& change) {
        for (std::size_t i = 0; i < settings.size(); ++i)
            if (settings[i].value != settings_[i].value) write(change, i, settings[i].value);
    }));
    settings_ = std::move(settings);
    return true;
}

} // namespace kumiusd::ui
