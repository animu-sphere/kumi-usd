#include <workbench/prim_rows.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/primRange.h>
#pragma warning(pop)
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

namespace {

Usd_PrimFlagsPredicate shown() { return UsdTraverseInstanceProxies(UsdPrimIsDefined && !UsdPrimIsAbstract); }

bool unloaded(const UsdPrim& prim) { return prim.IsActive() && !prim.IsLoaded() && prim.HasAuthoredPayloads(); }

void browse(const UsdPrim& prim, std::size_t depth, const SdfPathSet& expanded, std::vector<PrimRow>& rows) {
    const auto children = prim.GetFilteredChildren(shown());
    const bool branch = !children.empty();
    const auto path = prim.GetPath();
    const bool open = branch && expanded.contains(path);
    rows.push_back({path, depth, prim.IsActive(), branch, open, unloaded(prim)});
    if (!open) return;
    for (const auto& child : children) browse(child, depth + 1, expanded, rows);
}

void search(const UsdStageRefPtr& stage, const std::string& text, PrimRows& result) {
    const auto wanted = TfStringToLowerAscii(text);
    // The visited prim and its ancestors, and whether each has a row.
    std::vector<std::pair<UsdPrim, bool>> lineage{{stage->GetPseudoRoot(), false}};
    for (const auto& prim : UsdPrimRange::Stage(stage, shown())) {
        lineage.resize(prim.GetPath().GetPathElementCount());
        lineage.emplace_back(prim, false);
        if (TfStringToLowerAscii(prim.GetName().GetString()).find(wanted) == std::string::npos) continue;
        if (result.matches == PrimRows::match_limit) {
            result.complete = false;
            return;
        }
        ++result.matches;
        for (std::size_t i = 0; i < lineage.size(); ++i)
            if (!std::exchange(lineage[i].second, true)) {
                const auto& found = lineage[i].first;
                result.rows.push_back(
                    {.path = found.GetPath(), .depth = i + 1, .active = found.IsActive(), .unloaded = unloaded(found)});
            }
    }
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

PrimRows read_prim_rows(const UsdStageRefPtr& stage, const PrimBrowsing& browsing, Revision revision) {
    PrimRows result{.revision = revision, .search = browsing.search};
    if (!stage) return result;
    if (browsing.search.empty()) {
        browse(stage->GetPseudoRoot(), 1, browsing.expanded, result.rows);
    } else {
        search(stage, browsing.search, result);
        result.rows = fold(std::move(result.rows), browsing.collapsed);
    }
    return result;
}

} // namespace kumiusd::workbench
