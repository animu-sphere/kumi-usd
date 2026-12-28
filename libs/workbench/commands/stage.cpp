#include <workbench/workbench.hpp>
#include "stage_queries.hpp"
#pragma warning(push, 0)
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/variantSets.h>
#include <pxr/usd/usdGeom/camera.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdGeom/visibilityAPI.h>
#pragma warning(pop)
#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

using usd::Diagnostic;

namespace {

bool in_instance(const UsdPrim& prim) { return prim.IsInstanceProxy() || prim.IsInPrototype() || prim.IsPrototype(); }

} // namespace

Result Workbench::run(const OpenStage& command) {
    if (command.path.empty()) return refused("The path of the stage is empty");
    usd::WorkingSet working_set;
    if (!command.payloads) working_set.payloads = UsdStageLoadRules::LoadNone();
    for (const auto& path : command.mask)
        if (!path.IsAbsolutePath() || !path.IsAbsoluteRootOrPrimPath())
            return refused("<" + path.GetString() + "> in the population mask is not the path of a prim");
    if (!command.mask.empty()) working_set.mask = UsdStagePopulationMask(command.mask);
    std::vector<Diagnostic> diagnostics;
    auto opened = usd::OpenedStage::open(command.path, diagnostics, working_set);
    if (!opened) return not_opened(command.path, std::move(diagnostics));
    for (const auto& path : command.mask)
        if (!opened->stage()->GetPrimAtPath(path))
            diagnostics.push_back({Diagnostic::Severity::warning,
                                   "The stage has no prim at <" + path.GetString() + "> in the population mask"});
    if (!command.camera.IsEmpty() && !has_camera(opened->stage(), command.camera)) {
        diagnostics.push_back(
            {Diagnostic::Severity::error, "The stage has no camera at <" + command.camera.GetString() + ">"});
        return not_opened(command.path, std::move(diagnostics));
    }
    const auto start = opened->stage()->GetStartTimeCode();
    const auto kinds = session_.browsing.kinds; // How a person looks at any stage.
    session_ = {
        .opened = std::move(opened), .first_camera = command.camera, .scene_camera = command.camera, .time = start};
    session_.browsing.kinds = kinds;
    ++revision_;
    prim_rows_.reset(); // Even if the other stage has the same ones.
    drop_selected();
    cameras_.reset();
    stage_bounds_.reset();
    free_camera_.reset();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const ReopenStage&) {
    const auto path = stage()->GetRootLayer()->GetIdentifier();
    std::vector<Diagnostic> diagnostics;
    auto opened = usd::OpenedStage::open(path, diagnostics, session_.opened->working_set());
    if (!opened) return not_opened(path, std::move(diagnostics));
    session_.opened = std::move(opened);
    ++revision_;
    drop_outdated({.resynced = {SdfPath::AbsoluteRootPath()}});
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const ReloadLayers&) {
    std::vector<Diagnostic> diagnostics;
    session_.opened->reload(diagnostics);
    settle();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const LoadPrims& command) {
    SdfPathSet paths;
    for (const auto& path : command.paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        if (loadable(stage()->GetPrimAtPath(path))) paths.insert(path);
    }
    if (paths.empty()) return refused("No prim to load or unload is active and has a payload or is a model group");
    std::vector<Diagnostic> diagnostics;
    session_.opened->set_loaded(paths, command.loaded, diagnostics);
    settle();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const SetVariant& command) {
    const auto name = "<" + command.prim.GetString() + ">";
    if (!has_prim(command.prim)) return refused("The stage has no prim at " + name);
    const auto prim = stage()->GetPrimAtPath(command.prim);
    if (in_instance(prim)) return refused(name + " is in an instance, so it cannot be edited");
    const auto sets = prim.GetVariantSets();
    if (!sets.HasVariantSet(command.variant_set))
        return refused(name + " has no variant set \"" + command.variant_set + "\"");
    const auto set = sets.GetVariantSet(command.variant_set);
    if (!command.variant.empty()) {
        const auto variants = set.GetVariantNames();
        if (std::ranges::find(variants, command.variant) == variants.end())
            return refused("The variant set \"" + command.variant_set + "\" of " + name + " has no variant \"" +
                           command.variant + "\"");
        if (set.GetVariantSelection() == command.variant) return succeeded();
    }
    std::vector<Diagnostic> diagnostics;
    if (!session_.opened->select_variant(command.prim, command.variant_set, command.variant, diagnostics)) {
        diagnostics.push_back({Diagnostic::Severity::error, "Cannot select a variant of " + name});
        return {Outcome::failed, std::move(diagnostics), revision_};
    }
    settle();
    return succeeded(std::move(diagnostics));
}

Result Workbench::edit_prims(const SdfPathVector& paths, const std::function<bool(const UsdPrim&)>& editable,
                             const std::function<bool(UsdPrim)>& edit, std::string reason) {
    SdfPathSet accepted;
    for (const auto& path : paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        const auto prim = stage()->GetPrimAtPath(path);
        if (prim.IsActive() && !in_instance(prim) && editable(prim)) accepted.insert(path);
    }
    if (accepted.empty()) return refused(std::move(reason));
    std::vector<Diagnostic> diagnostics;
    const auto edit_all = [&] {
        bool done = true;
        for (const auto& path : accepted) done = edit(stage()->GetPrimAtPath(path)) && done;
        return done;
    };
    const bool done = session_.opened->edit_session(edit_all, diagnostics);
    settle();
    if (done) return succeeded(std::move(diagnostics));
    diagnostics.push_back({Diagnostic::Severity::error, "Cannot edit all of the prims"});
    return {Outcome::failed, std::move(diagnostics), revision_};
}

Result Workbench::run(const SetVisibility& command) {
    const auto edit = [&](UsdPrim prim) {
        const auto attribute = UsdGeomImageable(prim).GetVisibilityAttr();
        if (command.visibility == Visibility::from_files)
            return !stage()->GetSessionLayer()->GetAttributeAtPath(attribute.GetPath()) ||
                   prim.RemoveProperty(UsdGeomTokens->visibility);
        const auto& wanted =
            command.visibility == Visibility::invisible ? UsdGeomTokens->invisible : UsdGeomTokens->inherited;
        TfToken now;
        if (!attribute.ValueMightBeTimeVarying() && attribute.Get(&now) && now == wanted) return true;
        return attribute.Set(wanted);
    };
    return edit_prims(
        command.paths, [](const UsdPrim& prim) { return bool(UsdGeomImageable(prim)); }, edit,
        "No prim to show or hide is active, imageable and outside of instances");
}

Result Workbench::run(const ShowGuides& command) {
    const auto edit = [&](UsdPrim prim) {
        // Applying it again would only make OpenUSD compose the prim anew.
        const auto api =
            prim.HasAPI<UsdGeomVisibilityAPI>() ? UsdGeomVisibilityAPI(prim) : UsdGeomVisibilityAPI::Apply(prim);
        return api &&
               api.CreateGuideVisibilityAttr().Set(command.shown ? UsdGeomTokens->visible : UsdGeomTokens->invisible);
    };
    return edit_prims(
        command.paths, [](const UsdPrim& prim) { return prim.IsA<UsdGeomCamera>(); }, edit,
        "No prim to show or hide the guides of is an active camera outside of instances");
}

Result Workbench::not_opened(const std::string& path, std::vector<Diagnostic> diagnostics) {
    settle();
    diagnostics.push_back({Diagnostic::Severity::error, "Cannot open the stage " + path});
    return {Outcome::failed, std::move(diagnostics), revision_};
}

} // namespace kumiusd::workbench
