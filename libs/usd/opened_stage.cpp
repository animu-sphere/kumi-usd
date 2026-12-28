#include <usd/opened_stage.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/errorMark.h>
#include <pxr/usd/pcp/errors.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/fileFormat.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/editContext.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/variantSets.h>
#pragma warning(pop)
#include <algorithm>
#include <set>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::usd {

namespace {

// Reads a layer whose file has changed. False if that fails, which leaves the layer as it was. SdfLayer::Reload() does
// not tell a failure from a file that did not change.
bool read_again(const SdfLayerHandle& layer) {
    return layer->IsAnonymous() || SdfLayer::ReloadLayers({layer}); // Without a file, it would lose its content.
}

// Moves OpenUSD's errors to the diagnostics, each once.
void take_errors(TfErrorMark& errors, Diagnostic::Severity severity, std::vector<Diagnostic>& diagnostics) {
    for (const auto& error : errors)
        if (std::ranges::find(diagnostics, error.GetCommentary(), &Diagnostic::message) == diagnostics.end())
            diagnostics.push_back({severity, error.GetCommentary()});
    errors.Clear(); // The caller has them now.
}

// Reads the layers of a stage again whose files changed, and appends all that is wrong with the stage.
void update(const UsdStageRefPtr& stage, TfErrorMark& errors, std::vector<Diagnostic>& diagnostics) {
    // A layer that changed can bring in more that were loaded before.
    std::set<SdfLayerHandle> read;
    for (bool more = true; more;) {
        more = false;
        const SdfChangeBlock block; // The stage follows after each round.
        for (const auto& layer : stage->GetUsedLayers()) {
            if (!read.insert(layer).second) continue;
            more = true;
            if (!read_again(layer))
                diagnostics.push_back(
                    {Diagnostic::Severity::warning,
                     "Cannot read the layer " + layer->GetIdentifier() + " again, so its former content is used"});
        }
    }
    take_errors(errors, Diagnostic::Severity::warning, diagnostics);
    for (const auto& error : stage->GetCompositionErrors())
        diagnostics.push_back({Diagnostic::Severity::warning, error->ToString()});
}

} // namespace

std::unique_ptr<OpenedStage> OpenedStage::open(const std::string& path, std::vector<Diagnostic>& diagnostics,
                                               const WorkingSet& working_set) {
    TfErrorMark errors;
    // OpenUSD would open a layer that is still loaded even if its file is gone or broken, so read that one first.
    if (const auto loaded = SdfLayer::Find(path); loaded && !read_again(loaded)) {
        take_errors(errors, Diagnostic::Severity::error, diagnostics);
        diagnostics.push_back({Diagnostic::Severity::error, "Cannot read the layer " + path + " again"});
        return nullptr;
    }
    const bool all = working_set.payloads == UsdStageLoadRules::LoadAll();
    auto stage = UsdStage::OpenMasked(path, working_set.mask, all ? UsdStage::LoadAll : UsdStage::LoadNone);
    take_errors(errors, Diagnostic::Severity::error, diagnostics);
    if (!stage) return nullptr;
    if (!all) stage->SetLoadRules(working_set.payloads);

    update(stage, errors, diagnostics);
    return std::make_unique<OpenedStage>(std::move(stage));
}

OpenedStage::OpenedStage(UsdStageRefPtr stage)
    : stage_(std::move(stage)),
      notice_(TfNotice::Register(TfCreateWeakPtr(this), &OpenedStage::on_changed, UsdStageWeakPtr(stage_))) {}

OpenedStage::~OpenedStage() { TfNotice::Revoke(notice_); }

void OpenedStage::reload(std::vector<Diagnostic>& diagnostics) {
    TfErrorMark errors;
    stage_->Reload(); // Also finds what was missing, and reads value clips.
    // Tells which layers it could not read, and reads those that only now came in.
    update(stage_, errors, diagnostics);
}

void OpenedStage::change(const std::function<void()>& run, std::vector<Diagnostic>& diagnostics) {
    const auto problems = [this] {
        std::set<std::string> result;
        for (const auto& error : stage_->GetCompositionErrors()) result.insert(error->ToString());
        return result;
    };
    const auto before = problems();
    TfErrorMark errors;
    run();
    take_errors(errors, Diagnostic::Severity::warning, diagnostics);
    for (const auto& problem : problems())
        if (!before.contains(problem)) diagnostics.push_back({Diagnostic::Severity::warning, problem});
}

void OpenedStage::set_loaded(const SdfPathSet& paths, bool loaded, std::vector<Diagnostic>& diagnostics) {
    change([&] { stage_->LoadAndUnload(loaded ? paths : SdfPathSet(), loaded ? SdfPathSet() : paths); }, diagnostics);
}

bool OpenedStage::select_variant(const SdfPath& prim, const std::string& variant_set, const std::string& variant,
                                 std::vector<Diagnostic>& diagnostics) {
    return edit_session(
        [&] { return stage_->GetPrimAtPath(prim).GetVariantSet(variant_set).SetVariantSelection(variant); },
        diagnostics);
}

bool OpenedStage::edit_session(const std::function<bool()>& edit, std::vector<Diagnostic>& diagnostics) {
    bool done = false;
    change(
        [&] {
            const UsdEditContext session(stage_, stage_->GetSessionLayer());
            done = edit();
        },
        diagnostics);
    return done;
}

void OpenedStage::on_changed(const UsdNotice::ObjectsChanged& notice) {
    if (!changes_) changes_.emplace();
    const auto add = [](SdfPathVector& paths, const UsdNotice::ObjectsChanged::PathRange& more) {
        for (const auto& path : more) paths.push_back(path);
    };
    add(changes_->resynced, notice.GetResyncedPaths());
    add(changes_->changed, notice.GetChangedInfoOnlyPaths());
    add(changes_->assets, notice.GetResolvedAssetPathsResyncedPaths());
}

std::vector<std::string> stage_extensions() {
    const auto all = SdfFileFormat::FindAllFileFormatExtensions();
    std::vector<std::string> result(all.begin(), all.end());
    std::ranges::stable_partition(result, [](const auto& extension) { return extension.starts_with("usd"); });
    return result;
}

} // namespace kumiusd::usd
