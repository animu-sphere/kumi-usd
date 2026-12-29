#include <workbench/workbench.hpp>
#include "stage_queries.hpp"
#pragma warning(push, 0)
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/variantSets.h>
#include <pxr/usd/usdGeom/camera.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/modelAPI.h>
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

// At every time. True for prims that are not imageable, which have no say.
bool set_visibility(const UsdPrim& prim, const TfToken& wanted) {
    const UsdGeomImageable imageable(prim);
    if (!imageable) return true;
    const auto attribute = imageable.GetVisibilityAttr();
    TfToken now;
    if (!attribute.ValueMightBeTimeVarying() && attribute.Get(&now) && now == wanted) return true;
    return attribute.Set(wanted);
}

// Hides the children of a prim except one, also those whose payload is not loaded.
bool hide_children(const UsdPrim& prim, const SdfPath& except = {}) {
    // Edits can make the stage compose anew, so they wait until the children are known.
    std::vector<UsdPrim> children;
    for (const auto& child : prim.GetFilteredChildren(UsdPrimIsActive && UsdPrimIsDefined && !UsdPrimIsAbstract))
        if (child.GetPath() != except) children.push_back(child);
    bool done = true;
    for (const auto& child : children) done = set_visibility(child, UsdGeomTokens->invisible) && done;
    return done;
}

// Like UsdGeomImageable::MakeVisible(), which looks only at the default time and so misses animated ancestors.
bool make_visible(const UsdPrim& prim, UsdTimeCode time) {
    const auto stage = prim.GetStage();
    const auto paths = prim.GetPath().GetPrefixes(); // From the root prim to this one.
    bool done = true, was_hidden = false;
    for (std::size_t i = 0; i + 1 < paths.size(); ++i) {
        const auto ancestor = stage->GetPrimAtPath(paths[i]);
        TfToken now;
        if (const UsdGeomImageable imageable(ancestor);
            imageable && imageable.GetVisibilityAttr().Get(&now, time) && now == UsdGeomTokens->invisible) {
            was_hidden = true;
            done = set_visibility(ancestor, UsdGeomTokens->inherited) && done;
        }
        if (was_hidden) done = hide_children(ancestor, paths[i + 1]) && done;
    }
    return set_visibility(stage->GetPrimAtPath(paths.back()), UsdGeomTokens->inherited) && done;
}

void remove_visibility(const SdfLayerHandle& layer) {
    SdfPathVector found;
    layer->Traverse(SdfPath::AbsoluteRootPath(), [&](const SdfPath& path) {
        if (path.IsPrimPropertyPath() && path.GetNameToken() == UsdGeomTokens->visibility) found.push_back(path);
    });
    const SdfChangeBlock block;
    for (const auto& path : found)
        layer->GetPrimAtPath(path.GetParentPath())->RemoveProperty(layer->GetPropertyAtPath(path));
}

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
    const auto display_names = session_.browsing.display_names;
    const auto kinds = session_.browsing.kinds; // How a person looks at any stage.
    session_ = {
        .opened = std::move(opened), .first_camera = command.camera, .scene_camera = command.camera, .time = start};
    session_.browsing.kinds = kinds;
    session_.browsing.display_names = display_names;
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
                             const std::function<bool(UsdPrim)>& edit, std::string reason,
                             const std::function<bool()>& prepare) {
    SdfPathSet accepted;
    for (const auto& path : paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        const auto prim = stage()->GetPrimAtPath(path);
        if (prim.IsActive() && !in_instance(prim) && editable(prim)) accepted.insert(path);
    }
    if (accepted.empty()) return refused(std::move(reason));
    std::vector<Diagnostic> diagnostics;
    const auto edit_all = [&] {
        bool done = !prepare || prepare();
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
        switch (command.visibility) {
            case Visibility::inherited:
                return set_visibility(prim, UsdGeomTokens->inherited);
            case Visibility::invisible:
                return set_visibility(prim, UsdGeomTokens->invisible);
            case Visibility::visible:
            case Visibility::only:
                return make_visible(prim, session_.time);
            case Visibility::from_files:
                break;
        }
        const auto attribute = prim.GetPath().AppendProperty(UsdGeomTokens->visibility);
        return !stage()->GetSessionLayer()->GetAttributeAtPath(attribute) ||
               prim.RemoveProperty(UsdGeomTokens->visibility);
    };
    const auto hide_all = [this] {
        remove_visibility(stage()->GetSessionLayer());
        return hide_children(stage()->GetPseudoRoot());
    };
    return edit_prims(
        command.paths, [](const UsdPrim& prim) { return bool(UsdGeomImageable(prim)); }, edit,
        "No prim to show or hide is active, imageable and outside of instances",
        command.visibility == Visibility::only ? std::function<bool()>(hide_all) : nullptr);
}

Result Workbench::run(const ResetVisibility&) {
    std::vector<Diagnostic> diagnostics;
    const auto reset = [this] {
        remove_visibility(stage()->GetSessionLayer());
        return true;
    };
    session_.opened->edit_session(reset, diagnostics);
    settle();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const ActivatePrims& command) {
    SdfPathVector accepted, differing;
    for (const auto& path : command.paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        const auto prim = stage()->GetPrimAtPath(path);
        if (!activatable(prim)) continue;
        accepted.push_back(path);
        if (prim.IsActive() != command.active) differing.push_back(path);
    }
    if (accepted.empty()) return refused("No prim to activate or deactivate is outside of instances");
    std::vector<Diagnostic> diagnostics;
    // All at once, because deactivating a prim removes those below it from the stage.
    const auto edit = [&] {
        const SdfChangeBlock block;
        return std::ranges::all_of(differing, [&](const SdfPath& path) {
            const auto prim = SdfCreatePrimInLayer(stage()->GetSessionLayer(), path);
            if (prim) prim->SetActive(command.active);
            return bool(prim);
        });
    };
    if (!session_.opened->edit_session(edit, diagnostics)) {
        settle();
        diagnostics.push_back({Diagnostic::Severity::error, "Cannot edit all of the prims"});
        return {Outcome::failed, std::move(diagnostics), revision_};
    }
    if (!command.active) {
        const auto below_one = [&](const SdfPath& path) {
            return std::ranges::any_of(accepted, [&](const SdfPath& prim) { return path.HasPrefix(prim); });
        };
        if (std::erase_if(session_.selection, below_one) > 0) {
            forget_instances();
            drop_selected();
            select_property({});
        }
    }
    settle();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const SetDrawMode& command) {
    const auto edit = [&](UsdPrim prim) {
        const auto& name = UsdGeomTokens->modelDrawMode;
        if (command.mode == ModelDrawMode::from_files)
            return !stage()->GetSessionLayer()->GetAttributeAtPath(prim.GetPath().AppendProperty(name)) ||
                   prim.RemoveProperty(name);
        const auto& wanted = command.mode == ModelDrawMode::cards    ? UsdGeomTokens->cards
                             : command.mode == ModelDrawMode::bounds ? UsdGeomTokens->bounds
                             : command.mode == ModelDrawMode::origin ? UsdGeomTokens->origin
                                                                     : UsdGeomTokens->default_;
        // As in usdview, it stays inherited if it is.
        if (UsdGeomModelAPI(prim).ComputeModelDrawMode() == wanted) return true;
        const auto api = prim.HasAPI<UsdGeomModelAPI>() ? UsdGeomModelAPI(prim) : UsdGeomModelAPI::Apply(prim);
        return api && api.CreateModelDrawModeAttr().Set(wanted);
    };
    return edit_prims(
        command.paths, [](const UsdPrim& prim) { return prim.IsDefined() && prim.IsModel() && !prim.IsPseudoRoot(); },
        edit, "No prim to draw in another mode is an active model outside of instances");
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
