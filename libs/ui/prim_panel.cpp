#include <ui/dispatch.hpp>
#include <ui/prim_panel.hpp>
#include <kumihimo/input/collection_selection.hpp>
#include <algorithm>
#include <unordered_set>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::PrimRow;

namespace {

constexpr auto tree_id = "prims"; // In the view.

std::string describe(const PrimRow& row) {
    return (row.path.IsAbsoluteRootPath() ? "root" : row.path.GetName()) + (!row.active    ? " (inactive)"
                                                                            : !row.defined ? " (undefined)"
                                                                            : row.abstract ? " (abstract)"
                                                                            : row.unloaded ? " (unloaded)"
                                                                                           : "");
}

// Makes tree items of the rows from `at` on that have the depth, with their descendants.
std::vector<authoring::TreeTableRow> tree_items(const std::vector<PrimRow>& rows, std::size_t& at, std::size_t depth) {
    std::vector<authoring::TreeTableRow> items;
    while (at < rows.size() && rows[at].depth == depth) {
        const auto& row = rows[at++];
        authoring::TreeTableRow item{
            .key = row.path.GetString(), .cells = {{describe(row)}, {row.type}}, .action = "prims.select"};
        // Kumihimo rejects deeper trees, so what lies deeper is left out.
        if (depth == kumihimo::max_tree_depth) {
            while (at < rows.size() && rows[at].depth > depth) ++at;
        } else if (row.branch) {
            item.toggle_action = "prims.toggle";
            item.expanded = row.expanded;
            item.unloaded_children = !row.expanded;
            if (row.expanded) item.children = tree_items(rows, at, depth + 1);
        }
        items.push_back(std::move(item));
    }
    return items;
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
      items_(runtime.state("prim-items", authoring::share_rows(std::vector<authoring::TreeTableRow>{}))),
      selected_(runtime.state("prim-selection", std::vector<std::string>{})),
      search_(runtime.state("prim_search", take(runtime.text_edit_state("")))),
      summary_(runtime.state("prim-summary", std::string())) {
    const auto command = [&](const char* id, const char* label, std::function<void(authoring::Change&)> run) {
        view_.command(id, take(runtime.command(authoring::Command(id, label).run(std::move(run)))));
    };
    take(runtime.command(
        authoring::Command("prims.select", "Select prim").run([this](authoring::Change& change) { select(change); })));
    take(runtime.command(
        authoring::Command("prims.toggle", "Expand or collapse prim").run([this](authoring::Change& change) {
            toggle(change);
        })));
    // The runtime scrolls by itself; the command only accepts it.
    command("prims.scroll", "Scroll prims", [](authoring::Change&) {});
    (void)runtime.on_accept(search_, [this](const kumihimo::TextEditState& edited) {
        if (rows_ && edited.text != rows_->search) submit_(workbench::SearchPrims{edited.text});
    });
    view_.element("tree", [this] { return compose_tree(); });
    view_.value("summary", summary_).bind("search", search_);
    // The runtime supplies these to the view it mounts, but not to one placed in it.
    placed_.scroll_boxes([&runtime](std::string_view id) { return runtime.scroll(id); })
        .virtual_layouts([&runtime](std::string_view id) { return runtime.virtual_layout(id); });
}

authoring::Element PrimPanel::compose() const { return take(view_.compose(placed_)); }

// In C++, because a view cannot write a TreeTable: https://github.com/animu-sphere/kumihimo/issues/674. Its style is the
// view's.
authoring::Element PrimPanel::compose_tree() const {
    using kumihimo::GridTrack;
    authoring::TreeTableProps props{.node = {.id = tree_id,
                                             .classes = {take(view_.style_class("Tree"))},
                                             .style = {.width = kumihimo::Dimension::points(0), .grow = 1.f}},
                                    .striped = true,
                                    .virtual_rows = authoring::VirtualRows{.layout = runtime_.virtual_layout(tree_id)}};
    return authoring::TreeTable(
        "Prims", authoring::MultipleSelection{selected_.read()},
        {{"name", "Prim Name", GridTrack::fraction(3)}, {"type", "Type", GridTrack::fraction(1)}}, items_.read(),
        std::move(props));
}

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
    rows_ = rows; // Before the update, which must not take the workbench's own search for an edit.
    take(runtime_.update([&](authoring::Change& change) {
        if (changed) {
            std::size_t at = 0;
            change.set(items_, authoring::share_rows(tree_items(rows->rows, at, 1)));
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
