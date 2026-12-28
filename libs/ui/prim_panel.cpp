#include <ui/dispatch.hpp>
#include <ui/prim_panel.hpp>
#include <kumihimo/input/collection_selection.hpp>
#include <algorithm>
#include <unordered_set>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::PrimRow;
using Items = authoring::SharedRows<authoring::TreeTableRow>;

namespace {

constexpr auto tree_id = "prims"; // In the view.

std::string describe(const PrimRow& row) {
    return (row.path.IsAbsoluteRootPath() ? "root" : row.path.GetName()) + (!row.active    ? " (inactive)"
                                                                            : !row.defined ? " (undefined)"
                                                                            : row.abstract ? " (abstract)"
                                                                            : row.unloaded ? " (unloaded)"
                                                                                           : "");
}

// Where the descendants of a row end.
std::size_t behind(const std::vector<PrimRow>& rows, std::size_t at) {
    const auto depth = rows[at].depth;
    do ++at;
    while (at < rows.size() && rows[at].depth > depth);
    return at;
}

// The tree item of a row, without its descendants.
authoring::TreeTableRow item_of(const PrimRow& row) {
    authoring::TreeTableRow item{.key = row.path.GetString(), .cells = {{describe(row)}, {row.type}}};
    // Kumihimo rejects deeper trees, so what lies deeper is left out.
    if (row.branch && row.depth < kumihimo::max_tree_depth) {
        item.expanded = row.expanded;
        item.unloaded_children = !row.expanded;
    }
    return item;
}

// The same with its descendants. Moves `at` behind them.
authoring::TreeTableRow tree_of(const std::vector<PrimRow>& rows, std::size_t& at) {
    const auto& row = rows[at];
    auto item = item_of(row);
    if (item.expanded)
        for (++at; at < rows.size() && rows[at].depth > row.depth;) item.children.push_back(tree_of(rows, at));
    else
        at = behind(rows, at);
    return item;
}

Items share(const std::vector<PrimRow>& rows) {
    std::vector<authoring::TreeTableRow> items;
    for (std::size_t at = 0; at < rows.size();) items.push_back(tree_of(rows, at));
    return authoring::share_rows(std::move(items));
}

// The items of `after`, given those of `before`. Makes only the ones that differ, unless these are many.
Items follow(const Items& items, const std::vector<PrimRow>& before, const std::vector<PrimRow>& after) {
    // What lies between the first and the last difference in the order of the prims.
    std::size_t first = 0, last_before = before.size(), last_after = after.size();
    while (first < last_before && first < last_after && before[first].path == after[first].path) ++first;
    while (last_before > first && last_after > first && before[last_before - 1].path == after[last_after - 1].path)
        --last_before, --last_after;
    const auto limit = std::max<std::size_t>(16, (before.size() + after.size()) / 8);
    if (first == 0 || last_before - first + last_after - first > limit) return share(after);
    std::unordered_set<pxr::SdfPath, pxr::SdfPath::Hash> old, current;
    for (auto i = first; i < last_before; ++i) old.insert(before[i].path);
    for (auto i = first; i < last_after; ++i) current.insert(after[i].path);

    authoring::RowEdits<authoring::TreeTableRow> edits;
    std::size_t made = 0;
    std::vector<std::size_t> levels; // The last row of each depth in `after`, down from the root to the one before `j`.
    const auto key = [](const PrimRow& row) { return row.path.GetString(); };
    for (std::size_t i = 0, j = 0; i < before.size() || j < after.size();) {
        if (made > limit) return share(after);
        if (i < before.size() && before[i].depth > kumihimo::max_tree_depth) {
            ++i;
            continue;
        }
        if (j < after.size() && after[j].depth > kumihimo::max_tree_depth) {
            ++j;
            continue;
        }
        const auto row = j;
        if (i < before.size() && j < after.size() && before[i].path == after[j].path) {
            if (before[i].expanded != after[j].expanded) {
                edits.replace(key(after[row]), tree_of(after, j));
                i = behind(before, i);
                made += j - row;
            } else {
                if (before[i] != after[j]) {
                    edits.set(key(after[row]), item_of(after[row]));
                    ++made;
                }
                ++i, ++j;
            }
        } else if (i < last_before && !current.contains(before[i].path)) {
            edits.remove(key(before[i]));
            i = behind(before, i);
            ++made;
            continue;
        } else if (j < last_after && !old.contains(after[j].path)) {
            const auto depth = after[row].depth;
            auto item = tree_of(after, j);
            made += j - row;
            const auto& parent = after[levels[depth - 2]]; // The stage's root is in both, so there is one.
            if (levels.size() >= depth)
                edits.insert_after(key(after[levels[depth - 1]]), std::move(item));
            else if (i < before.size() && before[i].path.GetParentPath() == parent.path)
                edits.insert_before(key(before[i]), std::move(item));
            else
                edits.append_to(key(parent), std::move(item));
        } else {
            return share(after); // In another order.
        }
        levels.resize(after[row].depth);
        levels.back() = row;
    }
    return take(authoring::edit_rows(items, std::move(edits)));
}

// The prim whose row, or its disclosure triangle, requested a command.
pxr::SdfPath requested_prim(const authoring::Change& change) {
    std::string_view control = change.control();
    for (const std::string_view prefix : {"prims-item-", "prims-toggle-"})
        if (control.starts_with(prefix)) return pxr::SdfPath(std::string(control.substr(prefix.size())));
    return {};
}

std::string describe(const workbench::PrimRows& rows) {
    if (rows.search.empty()) return {};
    if (!rows.complete) return "First " + std::to_string(rows.matches) + " matches";
    return rows.matches == 0 ? "No matches" : rows.matches == 1 ? "1 match" : std::to_string(rows.matches) + " matches";
}

} // namespace

PrimPanel::PrimPanel(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)),
      items_(runtime.state("prim-items", share({}))),
      selected_(runtime.state("prim-selection", std::vector<std::string>{})),
      search_(runtime.state("prim_search", take(runtime.text_edit_state("")))),
      summary_(runtime.state("prim-summary", std::string())) {
    const auto command = [&](const char* id, const char* label, std::function<void(authoring::Change&)> run) {
        view_.command(id, take(runtime.command(authoring::Command(id, label).run(std::move(run)))));
    };
    command("prims.select", "Select prim", [this](authoring::Change& change) { select(change); });
    command("prims.toggle", "Expand or collapse prim", [this](authoring::Change& change) { toggle(change); });
    // The runtime scrolls by itself; the command only accepts it.
    command("prims.scroll", "Scroll prims", [](authoring::Change&) {});
    (void)runtime.on_accept(search_, [this](const kumihimo::TextEditState& edited) {
        if (rows_ && edited.text != rows_->search) submit_(workbench::SearchPrims{edited.text});
    });
    view_.data("tree", authoring::Value<Items>(items_))
        .list("selected", authoring::Value<std::vector<std::string>>(selected_));
    view_.value("summary", summary_).bind("search", search_);
    // The runtime supplies these to the view it mounts, but not to one placed in it.
    placed_.scroll_boxes([&runtime](std::string_view id) { return runtime.scroll(id); })
        .virtual_layouts([&runtime](std::string_view id) { return runtime.virtual_layout(id); });
}

authoring::Element PrimPanel::compose() const { return take(view_.compose(placed_)); }

bool PrimPanel::show(const workbench::Workbench& workbench) {
    const auto rows = workbench.prim_rows();
    const bool searched = !rows_ || rows->search != rows_->search;
    const bool selected = workbench.selection() != selection_;
    const bool edited = search_.read().text != rows->search;
    if (rows == rows_ && !selected && !edited) return false;

    const std::unordered_set<pxr::SdfPath, pxr::SdfPath::Hash> selection(workbench.selection().begin(),
                                                                         workbench.selection().end());
    std::vector<std::string> keys;
    if (!selection.empty())
        for (const auto& row : rows->rows)
            if (row.depth <= kumihimo::max_tree_depth && selection.contains(row.path))
                keys.push_back(row.path.GetString());
    // Selecting several rows must not scroll away from the one that was clicked.
    const bool reveal = !keys.empty() && (searched || (selected && selection.size() == 1));
    const bool changed = rows != rows_;
    // Before the update, which must not take the workbench's own search for an edit.
    const auto shown = std::exchange(rows_, rows);
    take(runtime_.update([&](authoring::Change& change) {
        if (changed) {
            change.set(items_, shown ? follow(items_.read(), shown->rows, rows->rows) : share(rows->rows));
            change.set(summary_, describe(*rows));
        }
        if (reveal) change.reveal_item(tree_id, keys.front());
        change.set(selected_, keys);
        // Something other than typing changed the search, such as opening another stage.
        if (edited) change.set(search_, take(runtime_.text_edit_state(rows->search)));
    }));
    selection_ = workbench.selection();
    return true;
}

void PrimPanel::select(const authoring::Change& change) {
    const auto path = requested_prim(change);
    if (path.IsEmpty() || !rows_) return;
    const auto key = path.GetString();
    const auto gesture = kumihimo::selection_gesture(change.modifiers());
    if (gesture == kumihimo::SelectionGesture::replace) {
        anchor_ = key;
        return submit_(workbench::SelectPrims{{path}});
    }
    std::vector<std::string> order;
    for (const auto& row : rows_->rows) order.push_back(row.path.GetString());
    kumihimo::CollectionSelection selection{.anchor = anchor_};
    for (const auto& each : selection_) selection.keys.push_back(each.GetString());
    const auto next = kumihimo::select_items(order, selection, key, gesture);
    if (!next) return;
    anchor_ = next->anchor;
    workbench::SelectPrims command;
    for (const auto& each : next->keys) command.paths.emplace_back(each);
    submit_(std::move(command));
}

void PrimPanel::toggle(const authoring::Change& change) {
    if (!rows_) return;
    const auto row = std::ranges::find(rows_->rows, requested_prim(change), &PrimRow::path);
    if (row != rows_->rows.end()) submit_(workbench::ExpandPrim{row->path, !row->expanded});
}

} // namespace kumiusd::ui
