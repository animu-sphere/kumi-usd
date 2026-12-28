#include <workbench/workbench.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <variant>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

constexpr auto no_renderer = "There is no renderer";

} // namespace

Result Workbench::run(const ShowOutput& command) {
    if (!renderer_) return refused(no_renderer);
    const auto outputs = renderer_->outputs();
    if (std::ranges::find(outputs, command.output) == outputs.end())
        return refused("The renderer has no output " + command.output.GetString());
    display_.output = command.output;
    return succeeded();
}

Result Workbench::run(const UseRenderer& command) {
    if (!renderer_) return refused(no_renderer);
    if (command.renderer == renderer_->id()) return succeeded();
    const auto choices = renderer_->choices();
    if (std::ranges::find(choices, command.renderer, &RendererChoice::id) == choices.end())
        return refused("There is no renderer with the ID " + command.renderer.GetString());
    if (auto problem = renderer_->switch_to(command.renderer)) return failed(*std::move(problem));
    const auto outputs = renderer_->outputs();
    if (std::ranges::find(outputs, display_.output) == outputs.end()) display_.output = ShowOutput{}.output;
    return succeeded();
}

Result Workbench::run(const SetRendererSettings& command) {
    if (!renderer_) return refused(no_renderer);
    const auto settings = renderer_->settings();
    const auto find = [&](const TfToken& key) { return std::ranges::find(settings, key, &RendererSetting::key); };
    for (const auto& [key, value] : command.values) {
        const auto setting = find(key);
        if (setting == settings.end()) return refused("The renderer has no setting " + key.GetString());
        if (setting->value.index() != value.index())
            return refused("The renderer's setting " + key.GetString() + " has another type");
        const auto* number = std::get_if<float>(&value);
        if (number && !std::isfinite(*number))
            return refused("The renderer's setting " + key.GetString() + " needs a finite number");
    }
    for (std::size_t i = 0; i < command.values.size(); ++i) {
        const auto& [key, value] = command.values[i];
        if (renderer_->set(key, value)) continue;
        for (std::size_t changed = 0; changed <= i; ++changed) {
            const auto& former = *find(command.values[changed].first);
            renderer_->set(former.key, former.value);
        }
        return failed("The renderer does not accept this value for " + find(key)->name);
    }
    return succeeded();
}

Result Workbench::run(const PauseRenderer& command) {
    if (!renderer_) return refused(no_renderer);
    if (!renderer_->can_pause()) return refused("The renderer cannot be paused");
    if (command.paused == renderer_->paused() || renderer_->pause(command.paused)) return succeeded();
    return failed(command.paused ? "The renderer did not pause" : "The renderer did not go on");
}

Result Workbench::run(const StopRenderer& command) {
    if (!renderer_) return refused(no_renderer);
    if (!renderer_->can_stop()) return refused("The renderer cannot be stopped");
    if (command.stopped == renderer_->stopped() || renderer_->stop(command.stopped)) return succeeded();
    return failed(command.stopped ? "The renderer did not stop" : "The renderer did not start again");
}

} // namespace kumiusd::workbench
