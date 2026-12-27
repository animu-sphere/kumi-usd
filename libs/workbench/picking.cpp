#include <workbench/picking.hpp>
#include <workbench/value_text.hpp>
#pragma warning(push, 0)
#include <pxr/usd/kind/registry.h>
#include <pxr/usd/usd/modelAPI.h>
#include <pxr/usd/usd/variantSets.h>
#include <pxr/usd/usdGeom/gprim.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/mesh.h>
#include <pxr/usd/usdGeom/pointBased.h>
#include <pxr/usd/usdGeom/pointInstancer.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdShade/material.h>
#include <pxr/usd/usdShade/materialBindingAPI.h>
#include <pxr/usd/usdShade/tokens.h>
#pragma warning(pop)

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

// By the kind that is authored, as in usdview, because prototypes of a point instancer do not count as models otherwise.
UsdPrim enclosing_model(UsdPrim prim) {
    for (prim = prim.GetParent(); prim; prim = prim.GetParent()) {
        TfToken kind;
        if (UsdModelAPI(prim).GetKind(&kind) && KindRegistry::IsA(kind, KindTokens->model)) return prim;
    }
    return prim;
}

UsdPrim outside_instances(UsdPrim prim) {
    while (prim.IsInstanceProxy()) prim = prim.GetParent();
    return prim;
}

} // namespace

std::optional<Picked> pick(const UsdStageRefPtr& stage, const Hit& hit, PickMode mode) {
    const auto prim = hit.prim.IsPrimPath() ? stage->GetPrimAtPath(hit.prim) : UsdPrim();
    if (!prim) return {};
    const auto instancer = hit.instancers.empty() ? UsdPrim() : stage->GetPrimAtPath(hit.instancers.front().first);
    const auto top = instancer ? instancer : prim;
    switch (mode) {
        case PickMode::models: {
            const auto model = prim.IsModel() ? prim : enclosing_model(prim);
            return Picked{(model ? model : prim).GetPath(), {}};
        }
        case PickMode::instances:
            // An instancer in a native instance gives way to that instance, which is selected as a whole.
            if (instancer && !instancer.IsInstanceProxy())
                return Picked{instancer.GetPath(), hit.instancers.front().second};
            break;
        case PickMode::prototypes:
            return Picked{prim.GetPath(),
                          hit.instancers.empty() ? std::nullopt : std::optional(hit.instancers.back().second)};
        case PickMode::prims:
            break;
    }
    return Picked{outside_instances(top).GetPath(), {}};
}

std::vector<std::string> describe(const UsdStageRefPtr& stage, const Hit& hit, double time) {
    std::vector<std::string> lines;
    const auto prim = hit.prim.IsPrimPath() ? stage->GetPrimAtPath(hit.prim) : UsdPrim();
    if (!prim) return lines;
    const auto add = [&](const std::string& line) { lines.push_back(one_line(line)); };
    const auto type = prim.GetTypeName().GetString();
    add(prim.GetPath().GetString() + (type.empty() ? "" : " (" + type + ")"));
    const auto model = enclosing_model(prim);
    if (model) add("Model: " + model.GetPath().GetString());

    if (const UsdGeomImageable imageable(prim); imageable) {
        if (imageable.GetVisibilityAttr().ValueMightBeTimeVarying()) add("Visibility varies over time");
        if (const auto purpose = imageable.ComputePurposeInfo(); purpose.purpose != UsdGeomTokens->default_)
            add("Purpose: " + purpose.purpose.GetString() +
                (imageable.GetPurposeAttr().HasAuthoredValue() ? "" : " (inherited)"));
    }
    if (const UsdGeomGprim gprim(prim); gprim) {
        bool double_sided = false;
        TfToken orientation;
        gprim.GetDoubleSidedAttr().Get(&double_sided);
        gprim.GetOrientationAttr().Get(&orientation);
        add(std::string(double_sided ? "Double" : "Single") + "-sided, " + orientation.GetString());
    }
    if (const UsdGeomPointBased shape(prim); shape) {
        VtValue points;
        shape.GetPointsAttr().Get(&points, time);
        auto line = "Points: " + std::to_string(points.GetArraySize());
        if (const UsdGeomMesh mesh(prim); mesh) {
            TfToken scheme;
            mesh.GetSubdivisionSchemeAttr().Get(&scheme);
            line += ", subdivision scheme: " + scheme.GetString();
        }
        add(line);
    }

    UsdRelationship general;
    bool bound = false;
    const UsdShadeMaterialBindingAPI binding(prim);
    for (const auto& purpose : {UsdShadeTokens->allPurpose, UsdShadeTokens->preview, UsdShadeTokens->full}) {
        UsdRelationship by;
        const auto material = binding.ComputeBoundMaterial(purpose, &by);
        const bool all = purpose == UsdShadeTokens->allPurpose;
        if (all) general = by;
        if (!material || (!all && by == general)) continue; // Named once if the general one also serves the purpose.
        bound = true;
        add("Material" + (all ? "" : " for " + purpose.GetString()) + ": " + material.GetPath().GetString());
    }
    if (!bound) add("No material");

    for (const auto& [path, index] : hit.instancers) {
        const UsdGeomPointInstancer instancer(stage->GetPrimAtPath(path));
        if (!instancer) continue;
        VtIntArray prototypes;
        instancer.GetProtoIndicesAttr().Get(&prototypes, time);
        add("Instance " + std::to_string(index) + " of " + std::to_string(prototypes.size()) + " in " +
            path.GetString());
    }
    auto instance = prim;
    while (instance && !instance.IsInstance()) instance = instance.GetParent();
    if (instance) add("Native instance: " + instance.GetPath().GetString());

    if (model) {
        VtDictionary info;
        UsdModelAPI(model).GetAssetInfo(&info);
        for (const auto& [name, value] : info) add("Asset " + name + ": " + describe(value));
        auto sets = model.GetVariantSets();
        for (const auto& name : sets.GetNames()) add("Variant " + name + ": " + sets.GetVariantSelection(name));
    }
    return lines;
}

} // namespace kumiusd::workbench
