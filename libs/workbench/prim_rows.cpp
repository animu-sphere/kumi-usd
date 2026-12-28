#include <workbench/prim_rows.hpp>
#include <workbench/value_text.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/primRange.h>
#pragma warning(pop)
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

// The prototypes, if they are shown.
std::vector<UsdPrim> prototypes(const UsdStageRefPtr& stage, const PrimKinds& kinds) {
    return kinds.prototypes ? stage->GetPrototypes() : std::vector<UsdPrim>{};
}

PrimRow row_of(const UsdPrim& prim, std::size_t depth) {
    return {.path = prim.GetPath(),
            .depth = depth,
            .type = one_line(prim.GetTypeName().GetString()),
            .active = prim.IsActive(),
            .defined = prim.IsDefined(),
            .abstract = prim.IsAbstract(),
            .unloaded = unloaded(prim)};
}

void browse(const UsdPrim& prim, std::size_t depth, const PrimBrowsing& browsing, const Usd_PrimFlagsPredicate& shown,
            std::vector<PrimRow>& rows) {
    const auto children = prim.GetFilteredChildren(shown);
    const auto more = prim.IsPseudoRoot() ? prototypes(prim.GetStage(), browsing.kinds) : std::vector<UsdPrim>{};
    auto row = row_of(prim, depth);
    row.branch = !children.empty() || !more.empty();
    row.expanded = row.branch && browsing.expanded.contains(row.path);
    rows.push_back(std::move(row));
    if (!rows.back().expanded) return;
    for (const auto& child : children) browse(child, depth + 1, browsing, shown, rows);
    for (const auto& child : more) browse(child, depth + 1, browsing, shown, rows);
}

void search(const UsdStageRefPtr& stage, const PrimBrowsing& browsing, PrimRows& result) {
    const auto wanted = TfStringToLowerAscii(browsing.search);
    const auto shown = predicate(browsing.kinds);
    // The visited prim and its ancestors, and whether each has a row.
    std::vector<std::pair<UsdPrim, bool>> lineage{{stage->GetPseudoRoot(), false}};
    // False once there are too many matches.
    const auto visit = [&](const UsdPrimRange& prims) {
        for (const auto& prim : prims) {
            lineage.resize(prim.GetPath().GetPathElementCount());
            lineage.emplace_back(prim, false);
            if (TfStringToLowerAscii(prim.GetName().GetString()).find(wanted) == std::string::npos) continue;
            if (result.matches == PrimRows::match_limit) return false;
            ++result.matches;
            for (std::size_t i = 0; i < lineage.size(); ++i)
                if (!std::exchange(lineage[i].second, true)) result.rows.push_back(row_of(lineage[i].first, i + 1));
        }
        return true;
    };
    result.complete = visit(UsdPrimRange::Stage(stage, shown));
    for (const auto& prototype : prototypes(stage, browsing.kinds))
        result.complete = result.complete && visit(UsdPrimRange(prototype, shown));
}

// Makes branches of the rows that have descendants among them, and drops those below collapsed ones.
std::vector<PrimRow> fold(std::vector<PrimRow> rows, const SdfPathSet& collapsed) {
    std::vector<PrimRow> result;
    for (std::size_t i = 0; i < rows.size();) {
        auto& row = rows[i];
        const auto depth = row.depth;
        ++i;
        row.branch = i < rows.size() && rows[i].depth > depth;
        row.expanded = row.branch && !collapsed.contains(row.path);
        if (!row.expanded)
            while (i < rows.size() && rows[i].depth > depth) ++i;
        result.push_back(std::move(row));
    }
    return result;
}

} // namespace

Usd_PrimFlagsPredicate predicate(const PrimKinds& kinds) {
    Usd_PrimFlagsConjunction wanted;
    if (!kinds.inactive) wanted &= UsdPrimIsActive;
    if (!kinds.undefined) wanted &= UsdPrimIsDefined;
    if (!kinds.abstract) wanted &= !UsdPrimIsAbstract;
    return UsdTraverseInstanceProxies(wanted);
}

bool unloaded(const UsdPrim& prim) { return prim.IsActive() && !prim.IsLoaded() && prim.HasAuthoredPayloads(); }

bool shows(const PrimKinds& kinds, const UsdPrim& prim) {
    if (prim.IsPseudoRoot()) return true;
    return predicate(kinds)(prim) && (kinds.prototypes || !prim.IsInPrototype());
}

PrimRows read_prim_rows(const UsdStageRefPtr& stage, const PrimBrowsing& browsing, Revision revision) {
    PrimRows result{.revision = revision, .search = browsing.search};
    if (!stage) return result;
    if (browsing.search.empty()) {
        browse(stage->GetPseudoRoot(), 1, browsing, predicate(browsing.kinds), result.rows);
    } else {
        search(stage, browsing, result);
        result.rows = fold(std::move(result.rows), browsing.collapsed);
    }
    return result;
}

} // namespace kumiusd::workbench
