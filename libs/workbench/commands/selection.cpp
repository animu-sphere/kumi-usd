#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/primRange.h>
#pragma warning(pop)
#include <algorithm>
#include <optional>
#include <string>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

Result Workbench::run(const SelectPrims& command) {
    SdfPathVector selection;
    for (const auto& path : command.paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        if (std::find(selection.begin(), selection.end(), path) == selection.end()) selection.push_back(path);
    }
    for (const auto& [path, indices] : command.instances) {
        if (std::ranges::find(selection, path) == selection.end())
            return refused("Instances of <" + path.GetString() + "> are to be selected, but not the prim");
        if (indices.empty() || *indices.begin() < 0)
            return refused("The instances of <" + path.GetString() + "> have no valid index");
    }
    if (selection != session_.selection) drop_selected();
    if (!session_.property.empty()) select_property({});
    session_.selection = std::move(selection);
    session_.instances = command.instances;
    bool revealed = false;
    for (const auto& path : session_.selection)
        for (auto parent = path.GetParentPath(); parent.IsAbsoluteRootOrPrimPath(); parent = parent.GetParentPath())
            revealed |= session_.browsing.expanded.insert(parent).second;
    // A search shows its own rows, and does not need to visit the stage again for this.
    if (revealed && session_.browsing.search.empty()) prim_rows_outdated_ = true;
    return succeeded();
}

std::optional<SelectPrims> Workbench::select_picked(const std::optional<Hit>& hit, PickGesture gesture) const {
    const auto picked = hit ? pick(stage(), *hit, pick_mode_) : std::nullopt;
    if (!picked) return gesture == PickGesture::replace ? std::optional(SelectPrims{}) : std::nullopt;
    const auto& [path, instance] = *picked;
    SelectPrims next;
    if (gesture != PickGesture::replace) next = {session_.selection, session_.instances};
    const auto found = std::ranges::find(next.paths, path);
    const auto of_prim = next.instances.find(path);
    const bool some = of_prim != next.instances.end();
    if (found == next.paths.end()) {
        next.paths.push_back(path);
        if (instance) next.instances[path] = {*instance};
    } else if (gesture == PickGesture::add || instance.has_value() != some) {
        // As in usdview, one instance takes the place of the whole prim, and the whole prim that of its instances.
        if (instance)
            next.instances[path].insert(*instance);
        else
            next.instances.erase(path);
    } else {
        // Toggles one of the instances, or deselects the prim. The last instance takes the prim along.
        if (instance && of_prim->second.erase(*instance) == 0) of_prim->second.insert(*instance);
        if (!instance || of_prim->second.empty()) {
            next.instances.erase(path);
            next.paths.erase(found);
        }
    }
    return next;
}

Result Workbench::run(const SetPickMode& command) {
    pick_mode_ = command.mode;
    return succeeded();
}

Result Workbench::run(const ShowPrimInfo& command) {
    prim_info_ = command.shown;
    return succeeded();
}

Result Workbench::run(const SelectProperty& command) {
    if (command.name == session_.property) return succeeded();
    if (!command.name.empty()) {
        if (session_.selection.size() != 1)
            return refused("A property can only be selected while one prim is selected");
        const auto& path = session_.selection.front();
        if (!SdfPath::IsValidNamespacedIdentifier(command.name) ||
            !stage()->GetPrimAtPath(path).HasProperty(TfToken(command.name)))
            return refused("<" + path.GetString() + "> has no property \"" + command.name + "\"");
    }
    select_property(command.name);
    return succeeded();
}

void Workbench::select_property(std::string name) {
    session_.property = std::move(name);
    session_.slice = {};
    value_rows_.reset();
    metadata_rows_.reset();
    layer_rows_.reset();
}

Result Workbench::run(const SliceValue& command) {
    if (session_.property.empty()) return refused("No property is selected, so there is no value to slice");
    if (command.slice.step == 0) return refused("The step of a slice must not be zero");
    if (command.slice == session_.slice) return succeeded();
    session_.slice = command.slice;
    value_rows_.reset();
    return succeeded();
}

Result Workbench::run(const ShowPrimKinds& command) {
    auto& browsing = session_.browsing;
    if (command.kinds == browsing.kinds) return succeeded();
    browsing.kinds = command.kinds;
    prim_rows_outdated_ = true;
    const auto hidden = std::erase_if(
        session_.selection, [&](const SdfPath& path) { return !shows(command.kinds, stage()->GetPrimAtPath(path)); });
    if (hidden == 0) return succeeded();
    forget_instances();
    select_property({});
    drop_selected();
    return succeeded();
}

Result Workbench::run(const UseDisplayNames& command) {
    if (std::exchange(session_.browsing.display_names, command.on) != command.on) prim_rows_outdated_ = true;
    return succeeded();
}

Result Workbench::run(const ExpandPrim& command) {
    if (!has_prim(command.path)) return refused("The stage has no prim at <" + command.path.GetString() + ">");
    auto& browsing = session_.browsing;
    const bool searching = !browsing.search.empty();
    auto& paths = searching ? browsing.collapsed : browsing.expanded;
    const bool listed = command.expanded != searching;
    if (listed ? paths.insert(command.path).second : paths.erase(command.path) > 0) prim_rows_outdated_ = true;
    return succeeded();
}

Result Workbench::run(const ExpandToDepth& command) {
    if (command.depth < 0) return refused("The depth " + std::to_string(command.depth) + " is negative");
    const auto depth = std::size_t(command.depth);
    auto& browsing = session_.browsing;
    SdfPathSet paths;
    if (!browsing.search.empty()) {
        const PrimBrowsing whole{
            .search = browsing.search, .kinds = browsing.kinds, .display_names = browsing.display_names};
        for (const auto& row : read_prim_rows(stage(), whole, session_.time, revision_).rows)
            if (row.branch && row.depth > depth) paths.insert(row.path);
        if (paths != browsing.collapsed) prim_rows_outdated_ = true;
        browsing.collapsed = std::move(paths);
        return succeeded();
    }
    std::size_t rows = 1; // The root's.
    // Adds the parents of the prims that get a row. False once there are too many.
    const auto visit = [&](UsdPrimRange prims) {
        for (auto prim = prims.begin(); prim != prims.end(); ++prim) {
            if (++rows > PrimRows::expand_limit) return false;
            const auto path = prim->GetPath();
            paths.insert(path.GetParentPath());
            if (path.GetPathElementCount() >= depth) prim.PruneChildren();
        }
        return true;
    };
    const auto shown = predicate(browsing.kinds);
    bool complete = depth == 0 || visit(UsdPrimRange::Stage(stage(), shown));
    if (depth > 0 && browsing.kinds.prototypes)
        for (const auto& prototype : stage()->GetPrototypes())
            complete = complete && visit(UsdPrimRange(prototype, shown));
    if (!complete)
        return refused("The prim tree would get more than " + std::to_string(PrimRows::expand_limit) +
                       " rows. Expand fewer levels");
    if (paths != browsing.expanded) prim_rows_outdated_ = true;
    browsing.expanded = std::move(paths);
    return succeeded();
}

Result Workbench::run(const SearchPrims& command) {
    auto& browsing = session_.browsing;
    if (command.text == browsing.search) return succeeded();
    browsing.search = command.text;
    browsing.collapsed.clear();
    prim_rows_outdated_ = true;
    return succeeded();
}

} // namespace kumiusd::workbench
