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
    prim_rows_.reset();
    property_rows_.reset();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const SelectPrims& command) {
    SdfPathVector selection;
    for (const auto& path : command.paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        if (std::find(selection.begin(), selection.end(), path) == selection.end()) selection.push_back(path);
    }
    if (selection != session_.selection) property_rows_.reset();
    session_.selection = std::move(selection);
    bool revealed = false;
    for (const auto& path : session_.selection)
        for (auto parent = path.GetParentPath(); parent.IsPrimPath(); parent = parent.GetParentPath())
            revealed |= session_.browsing.expanded.insert(parent).second;
    // A search shows its own rows, and does not need to visit the stage again for this.
    if (revealed && session_.browsing.search.empty()) prim_rows_.reset();
    return succeeded();
}

Result Workbench::run(const ExpandPrim& command) {
    if (!has_prim(command.path)) return refused("The stage has no prim at <" + command.path.GetString() + ">");
    auto& browsing = session_.browsing;
    const bool searching = !browsing.search.empty();
    auto& paths = searching ? browsing.collapsed : browsing.expanded;
    const bool listed = command.expanded != searching;
    if (listed ? paths.insert(command.path).second : paths.erase(command.path) > 0) prim_rows_.reset();
    return succeeded();
}

Result Workbench::run(const SearchPrims& command) {
    auto& browsing = session_.browsing;
    if (command.text == browsing.search) return succeeded();
    browsing.search = command.text;
    browsing.collapsed.clear();
    prim_rows_.reset();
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
    prim_rows_.reset();
    property_rows_.reset();
    const auto gone = [this](const SdfPath& path) { return !has_prim(path); };
    std::erase_if(session_.browsing.expanded, gone);
    std::erase_if(session_.browsing.collapsed, gone);
    std::erase_if(session_.selection, [this](const SdfPath& path) {
        if (has_prim(path)) return false;
        diagnostics_.push_back({Diagnostic::Severity::warning,
                                "<" + path.GetString() + "> is no longer selected, because it no longer exists"});
        return true;
    });
}

bool Workbench::has_prim(const SdfPath& path) const {
    return path.IsAbsoluteRootOrPrimPath() && stage()->GetPrimAtPath(path);
}

std::shared_ptr<const PrimRows> Workbench::prim_rows() const {
    if (!prim_rows_)
        prim_rows_ = std::make_shared<const PrimRows>(read_prim_rows(stage(), session_.browsing, revision_));
    return prim_rows_;
}

std::shared_ptr<const PropertyRows> Workbench::property_rows() const {
    const auto& selection = session_.selection;
    if (!property_rows_)
        property_rows_ = std::make_shared<const PropertyRows>(read_property_rows(
            stage(), selection.size() == 1 ? selection.front() : SdfPath(), session_.time, revision_));
    else if (property_rows_->time != session_.time && animated(*property_rows_))
        property_rows_ = std::make_shared<const PropertyRows>(at_time(*property_rows_, stage(), session_.time));
    return property_rows_;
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
