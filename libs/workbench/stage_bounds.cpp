#include <workbench/stage_bounds.hpp>
#pragma warning(push, 0)
#include <pxr/usd/kind/registry.h>
#include <pxr/usd/usd/modelAPI.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/primRange.h>
#include <pxr/usd/usd/relationship.h>
#include <pxr/usd/usd/typed.h>
#include <pxr/usd/usdGeom/bboxCache.h>
#include <pxr/usd/usdGeom/boundable.h>
#include <pxr/usd/usdGeom/gprim.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/modelAPI.h>
#include <pxr/usd/usdGeom/pointInstancer.h>
#include <pxr/usd/usdGeom/tokens.h>
#pragma warning(pop)
#include <algorithm>
#include <functional>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

// Above this, looking for what a change affects could take longer than measuring everything.
constexpr std::size_t comparison_limit = 100'000;

const auto drawn = UsdPrimIsActive && UsdPrimIsDefined && !UsdPrimIsAbstract;

template<class Value> void erase_below(std::map<SdfPath, Value>& map, const SdfPath& path) {
    const auto first = map.lower_bound(path); // Paths are ordered so that descendants follow their ancestor.
    auto last = first;
    while (last != map.end() && last->first.HasPrefix(path)) ++last;
    map.erase(first, last);
}

// Measures the parts at and below a prim as UsdGeomBBoxCache would when it unites them for the root.
class PartReader {
public:
    PartReader(UsdTimeCode time, const Purposes& purposes, std::map<SdfPath, GfRange3d>& parts)
        : time_(time), purposes_(tokens(purposes)), cache_(time, purposes_, /*useExtentsHint=*/true), parts_(parts) {}

    void read(const UsdPrim& prim) {
        for (auto each = prim; !each.IsPseudoRoot(); each = each.GetParent())
            if (!drawn(each) || !counts(each)) return;
        cache_.SetIncludedPurposes(purposes_);
        cache_.ComputeWorldBound(prim); // Measures all parts, on several threads. The rest only looks them up.
        visit(prim);
    }

private:
    bool counts(const UsdPrim& prim) const {
        if (!prim.IsA<UsdTyped>()) return true;
        const UsdGeomImageable imageable(prim);
        TfToken visibility;
        return imageable &&
               !(imageable.GetVisibilityAttr().Get(&visibility, time_) && visibility == UsdGeomTokens->invisible);
    }

    bool is_part(const UsdPrim& prim) const {
        if (prim.IsPseudoRoot()) return false;
        if (prim.IsA<UsdGeomBoundable>() || prim.IsInstance()) return true;
        TfToken kind;
        if (UsdModelAPI(prim).GetKind(&kind) &&
            (KindRegistry::IsA(kind, KindTokens->component) || KindRegistry::IsA(kind, KindTokens->subcomponent)))
            return true;
        VtVec3fArray hint;
        return prim.IsModel() && UsdGeomModelAPI(prim).GetExtentsHintAttr().Get(&hint, time_);
    }

    void visit(const UsdPrim& prim) {
        if (!is_part(prim)) {
            for (const auto& child : prim.GetFilteredChildren(drawn))
                if (counts(child)) visit(child);
            return;
        }
        // Each purpose by itself, because boxes that are united before they are aligned with the axes can be larger.
        GfRange3d range;
        for (const auto& purpose : purposes_) {
            cache_.SetIncludedPurposes({purpose});
            range.UnionWith(cache_.ComputeWorldBound(prim).ComputeAlignedRange());
        }
        parts_.insert_or_assign(prim.GetPath(),
                                range); // Also an empty one, so that a change below is known to be in it.
    }

    UsdTimeCode time_;
    TfTokenVector purposes_;
    UsdGeomBBoxCache cache_;
    std::map<SdfPath, GfRange3d>& parts_;
};

// Finds the prims that the bounds of others depend on, although they are neither above nor below them.
class TargetReader {
public:
    explicit TargetReader(std::map<SdfPath, SdfPathVector>& targets) : targets_(targets) {}

    void read(const UsdPrim& prim) {
        // Also what is not drawn itself, because it can still be a prototype.
        for (const auto& each : UsdPrimRange(prim, UsdPrimAllPrimsPredicate))
            if (auto found = of(each); !found.empty()) targets_.insert_or_assign(each.GetPath(), std::move(found));
    }

private:
    static void add(const UsdRelationship& relationship, SdfPathVector& result) {
        SdfPathVector direct, forwarded;
        relationship.GetTargets(&direct);
        relationship.GetForwardedTargets(&forwarded);
        for (const auto* paths : {&direct, &forwarded})
            for (const auto& path : *paths) result.push_back(path.GetAbsoluteRootOrPrimPath());
    }

    SdfPathVector of(const UsdPrim& prim) {
        SdfPathVector result;
        if (const UsdGeomPointInstancer instancer(prim); instancer) {
            add(instancer.GetPrototypesRel(), result);
        } else if (prim.IsA<UsdGeomBoundable>() && !prim.IsA<UsdGeomGprim>()) {
            // A plugin can compute the extent from anything that the prim names.
            for (const auto& relationship : prim.GetAuthoredRelationships()) add(relationship, result);
        }
        // OpenUSD ignores these without the API.
        static const TfToken binding("SkelBindingAPI"),
            names[] = {TfToken("skel:animationSource"), TfToken("skel:skeleton"), TfToken("skel:blendShapeTargets")};
        if (prim.HasAPI(binding))
            for (const auto& name : names)
                if (const auto relationship = prim.GetRelationship(name)) add(relationship, result);
        if (prim.IsInstance()) {
            const auto& more = of_prototype(prim.GetPrototype());
            result.insert(result.end(), more.begin(), more.end());
        }
        return result;
    }

    // What a prototype needs from outside. A change inside it is one to its instances anyway.
    const SdfPathVector& of_prototype(const UsdPrim& prototype) {
        const auto root = prototype.GetPath();
        if (const auto known = prototypes_.find(root); known != prototypes_.end()) return known->second;
        SdfPathVector result;
        for (const auto& each : UsdPrimRange(prototype, UsdPrimAllPrimsPredicate))
            for (const auto& path : of(each))
                if (!path.HasPrefix(root)) result.push_back(path);
        return prototypes_.emplace(root, std::move(result)).first->second;
    }

    std::map<SdfPath, SdfPathVector>& targets_;
    std::map<SdfPath, SdfPathVector> prototypes_;
};

} // namespace

void StageBounds::change(const UsdStageRefPtr& stage, const usd::StageChanges& changes) {
    if (!changes.assets.empty()) return reset();
    for (const auto* paths : {&changes.resynced, &changes.changed})
        for (const auto& path : *paths) {
            // Of a prim, only a resync matters.
            if (path.IsPropertyPath() ? !may_change_bounds(stage, path) : paths == &changes.changed) continue;
            const auto prim = path.GetAbsoluteRootOrPrimPath();
            // Of a prototype, any change is one to its instances. OpenUSD also names prototypes that come or go.
            outdated_.insert(UsdPrim::IsPathInPrototype(prim) ? prim.GetPrefixes().front() : prim);
        }
}

SdfPath StageBounds::around(const SdfPath& path) const {
    for (auto each = path; each.IsPrimPath(); each = each.GetParentPath())
        if (parts_.contains(each)) return each;
    return path;
}

SdfPathVector StageBounds::affected(const UsdStageRefPtr& stage) const {
    const SdfPathVector everything{SdfPath::AbsoluteRootPath()};
    SdfPathSet known;
    SdfPathVector result;
    const std::function<void(const SdfPath&)> add = [&](const SdfPath& path) {
        if (UsdPrim::IsPathInPrototype(path)) {
            const auto prototype = path.GetPrefixes().front();
            if (!known.insert(prototype).second) return;
            // An instance can itself be in a prototype.
            if (const auto prim = stage->GetPrimAtPath(prototype))
                for (const auto& instance : prim.GetInstances()) add(instance.GetPath());
        } else if (auto whole = around(path); known.insert(whole).second)
            result.push_back(std::move(whole));
    };
    for (const auto& path : outdated_) add(path);
    for (std::size_t i = 0; i < result.size(); ++i) { // Grows meanwhile, because a target can have targets too.
        if (result[i].IsAbsoluteRootPath() || result.size() * targets_.size() > comparison_limit) return everything;
        const auto changed = result[i];
        for (const auto& [prim, targets] : targets_)
            if (!prim.HasPrefix(changed) && std::ranges::any_of(targets, [&](const SdfPath& target) {
                    return target.HasPrefix(changed) || changed.HasPrefix(target);
                }))
                add(prim);
    }
    SdfPath::RemoveDescendentPaths(&result);
    return result;
}

const Sphere& StageBounds::measure(const UsdStageRefPtr& stage, UsdTimeCode time, const Purposes& purposes) {
    if (outdated_.empty()) return sphere_;
    // The parts must all be of one time.
    if (time != time_ || purposes != purposes_) reset();
    time_ = time;
    purposes_ = purposes;
    PartReader parts(time, purposes, parts_);
    TargetReader targets(targets_);
    for (const auto& path : affected(stage)) {
        erase_below(parts_, path);
        erase_below(targets_, path);
        if (const auto prim = stage->GetPrimAtPath(path)) {
            parts.read(prim);
            targets.read(prim);
        }
    }
    outdated_.clear();
    GfRange3d range;
    for (const auto& part : parts_) range.UnionWith(part.second);
    sphere_ = workbench::around(range).value_or(Sphere{});
    return sphere_;
}

} // namespace kumiusd::workbench
