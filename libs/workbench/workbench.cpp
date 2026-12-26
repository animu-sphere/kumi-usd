#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <algorithm>
#include <cmath>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

using usd::Diagnostic;

std::string_view id(const Command& command) {
    return std::visit([](const auto& value) { return value.id; }, command);
}

Kind kind(const Command& command) {
    return std::visit([](const auto& value) { return value.kind; }, command);
}

Result Workbench::succeeded(std::vector<Diagnostic> diagnostics) const {
    return {Outcome::succeeded, std::move(diagnostics), revision_};
}

Result Workbench::refused(std::string reason) const {
    return {Outcome::refused, {{Diagnostic::Severity::error, std::move(reason)}}, revision_};
}

Result Workbench::execute(const Request& request) {
    settle(); // So that the revision covers every change made before the command.
    if (request.revision && *request.revision != revision_)
        return refused("The request is based on revision " + std::to_string(*request.revision) +
                       ", but the stage is at revision " + std::to_string(revision_));
    if (!session_.opened && !std::holds_alternative<OpenStage>(request.command)) return refused("No stage is open");
    return std::visit([this](const auto& command) { return run(command); }, request.command);
}

Result Workbench::run(const OpenStage& command) {
    if (command.path.empty()) return refused("The path of the stage is empty");
    std::vector<Diagnostic> diagnostics;
    auto opened = usd::OpenedStage::open(command.path, diagnostics);
    if (!opened) {
        diagnostics.push_back({Diagnostic::Severity::error, "Cannot open the stage " + command.path});
        return {Outcome::failed, std::move(diagnostics), revision_};
    }
    const auto start = opened->stage()->GetStartTimeCode();
    session_ = {.opened = std::move(opened), .time = start};
    ++revision_;
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const SelectPrims& command) {
    SdfPathVector selection;
    for (const auto& path : command.paths) {
        if (!path.IsAbsoluteRootOrPrimPath() || !stage()->GetPrimAtPath(path))
            return refused("The stage has no prim at <" + path.GetString() + ">");
        if (std::find(selection.begin(), selection.end(), path) == selection.end()) selection.push_back(path);
    }
    session_.selection = std::move(selection);
    return succeeded();
}

Result Workbench::run(const SetTime& command) {
    if (!std::isfinite(command.time)) return refused("The time is not a finite number");
    session_.time = command.time;
    return succeeded();
}

Result Workbench::run(const SetPlaying& command) {
    session_.playing = command.playing;
    return succeeded();
}

void Workbench::settle() {
    if (!session_.opened || !session_.opened->take_changed()) return;
    ++revision_;
    std::erase_if(session_.selection, [this](const SdfPath& path) {
        if (stage()->GetPrimAtPath(path)) return false;
        diagnostics_.push_back({Diagnostic::Severity::warning,
                                "<" + path.GetString() + "> is no longer selected, because it no longer exists"});
        return true;
    });
}

bool Workbench::animating() const {
    return session_.playing && stage()->GetEndTimeCode() > stage()->GetStartTimeCode();
}

void Workbench::advance(double seconds) {
    if (!animating()) return;
    const auto start = stage()->GetStartTimeCode(), length = stage()->GetEndTimeCode() - start;
    const auto passed = std::fmod(session_.time - start + seconds * stage()->GetTimeCodesPerSecond(), length);
    session_.time = start + (passed < 0 ? passed + length : passed);
}

} // namespace kumiusd::workbench
