#include <workbench/prim_rows.hpp>
#include <workbench/value_text.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/work/loops.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/attributeQuery.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/primRange.h>
#include <pxr/usd/usdGeom/camera.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/modelAPI.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdGeom/visibilityAPI.h>
#pragma warning(pop)
#include <algorithm>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

// The prototypes, if they are shown.
std::vector<UsdPrim> prototypes(const UsdStageRefPtr& stage, const PrimKinds& kinds) {
    return kinds.prototypes ? stage->GetPrototypes() : std::vector<UsdPrim>{};
}

Shown visibility_at(const UsdAttributeQuery& query, double time) {
    TfToken value;
    return query.Get(&value, time) && value == UsdGeomTokens->invisible ? Shown::invisible : Shown::visible;
}

bool has_draw_mode(const UsdPrim& prim) {
    TfToken mode;
    const auto attribute = UsdGeomModelAPI(prim).GetModelDrawModeAttr();
    return attribute && attribute.Get(&mode) && mode != UsdGeomTokens->inherited;
}

// What usdview's further columns show, by its rules in UsdviewqUtils::PrimInfo.
void read_columns(const UsdPrim& prim, double time, bool display_names, PrimRow& row) {
    if (display_names && !prim.IsPseudoRoot()) row.display_name = one_line(prim.GetDisplayName());
    row.in_instance = prim.IsInstanceProxy() || prim.IsInPrototype() || prim.IsPrototype();
    if (!row.active) return;
    if (const UsdGeomImageable imageable{prim}) {
        const UsdAttributeQuery query(imageable.GetVisibilityAttr());
        row.visibility = visibility_at(query, time);
        row.visibility_animated = query.ValueMightBeTimeVarying();
    }
    if (prim.IsA<UsdGeomCamera>()) {
        TfToken guides;
        const auto attribute = UsdGeomVisibilityAPI(prim).GetGuideVisibilityAttr();
        const bool shown = attribute && attribute.Get(&guides) && guides == UsdGeomTokens->visible;
        row.guides = shown ? Shown::visible : Shown::invisible;
    }
    if (row.defined && !row.in_instance && !prim.IsPseudoRoot() && prim.IsModel()) {
        row.draw_mode = one_line(UsdGeomModelAPI(prim).ComputeModelDrawMode().GetString());
        row.draw_mode_edited = bool(prim.GetStage()->GetSessionLayer()->GetAttributeAtPath(
            prim.GetPath().AppendProperty(UsdGeomTokens->modelDrawMode)));
        if (!has_draw_mode(prim))
            for (auto above = prim.GetParent(); above && !row.draw_mode_inherited; above = above.GetParent())
                row.draw_mode_inherited = has_draw_mode(above);
    }
}

// Tells each row whether an ancestor hides it. All ancestors of a row have rows.
void pass_down_visibility(std::vector<PrimRow>& rows) {
    std::vector<bool> hides; // Whether the last row of each depth hides what is below it.
    for (auto& row : rows) {
        hides.resize(row.depth - 1);
        row.hidden_above = !hides.empty() && hides.back();
        hides.push_back(row.hidden_above || row.visibility == Shown::invisible);
    }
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
            auto name = browsing.display_names ? prim.GetDisplayName() : std::string();
            if (name.empty()) name = prim.GetName().GetString();
            if (TfStringToLowerAscii(name).find(wanted) == std::string::npos) continue;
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

PrimRows read_prim_rows(const UsdStageRefPtr& stage, const PrimBrowsing& browsing, double time, Revision revision) {
    PrimRows result{.revision = revision, .search = browsing.search};
    if (!stage) return result;
    if (browsing.search.empty()) {
        browse(stage->GetPseudoRoot(), 1, browsing, predicate(browsing.kinds), result.rows);
    } else {
        search(stage, browsing, result);
        result.rows = fold(std::move(result.rows), browsing.collapsed);
    }
    // Resolving values takes most of the time, and OpenUSD reads a stage from several threads safely.
    WorkParallelForN(result.rows.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i)
            read_columns(stage->GetPrimAtPath(result.rows[i].path), time, browsing.display_names, result.rows[i]);
    });
    pass_down_visibility(result.rows);
    result.animated = std::ranges::any_of(result.rows, &PrimRow::visibility_animated);
    return result;
}

std::optional<PrimRows> at_time(const PrimRows& rows, const UsdStageRefPtr& stage, double time) {
    std::optional<PrimRows> result;
    for (std::size_t i = 0; rows.animated && i < rows.rows.size(); ++i) {
        const auto& row = rows.rows[i];
        if (!row.visibility_animated) continue;
        const UsdGeomImageable imageable(stage->GetPrimAtPath(row.path));
        const auto visibility = visibility_at(UsdAttributeQuery(imageable.GetVisibilityAttr()), time);
        if (visibility == row.visibility) continue;
        if (!result) result = rows;
        result->rows[i].visibility = visibility;
    }
    if (result) pass_down_visibility(result->rows);
    return result;
}

} // namespace kumiusd::workbench
