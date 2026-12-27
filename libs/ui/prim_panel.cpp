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

constexpr auto tree_id = "prims", search_id = "prim-search";
constexpr auto select_command = "prims.select", toggle_command = "prims.toggle", search_command = "prims.edit_search";

// Makes tree items of the rows from `at` on that have the depth, with their descendants.
std::vector<authoring::TreeItem> tree_items(const std::vector<PrimRow>& rows, std::size_t& at, std::size_t depth) {
    std::vector<authoring::TreeItem> items;
    while (at < rows.size() && rows[at].depth == depth) {
        const auto& row = rows[at++];
        authoring::TreeItem item{.key = row.path.GetString(),
                                 .label = row.path.GetName() + (row.active ? "" : " (inactive)"),
                                 .action = select_command};
        // Kumihimo rejects deeper trees, so what lies deeper is left out.
        if (depth == kumihimo::max_document_depth) {
            while (at < rows.size() && rows[at].depth > depth) ++at;
        } else if (row.branch) {
            item.toggle_action = toggle_command;
            item.expanded = row.expanded;
            if (row.expanded) item.children = tree_items(rows, at, depth + 1);
            // Kumihimo takes an item for a branch only if it has children. This one stands for those that are not
            // read yet, and is never shown. No prim path ends with a slash. Remove it when Kumihimo resolves
            // https://github.com/animu-sphere/kumihimo/issues/635.
            else
                item.children = {{.key = item.key + "/", .label = "Not read", .action = select_command}};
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

PrimPanel::PrimPanel(authoring::Runtime& runtime, Submit submit)
    : runtime_(runtime), submit_(std::move(submit)),
      items_(runtime.state("prim-items", authoring::share_rows(std::vector<authoring::TreeItem>{}))),
      selected_(runtime.state("prim-selection", std::vector<std::string>{})),
      search_(runtime.state("prim-search", take(runtime.text_edit_state("")))),
      summary_(runtime.state("prim-summary", std::string())),
      // The runtime scrolls by itself; the command only accepts it.
      scroll_(
          take(runtime.command(authoring::Command("prims.scroll", "Scroll prims").run([](authoring::Change&) {})))) {
    take(runtime.command(
        authoring::Command(select_command, "Select prim").run([this](authoring::Change& change) { select(change); })));
    take(runtime.command(
        authoring::Command(toggle_command, "Expand or collapse prim").run([this](authoring::Change& change) {
            toggle(change);
        })));
    take(runtime.command(authoring::Command(search_command, "Search prims").run([this](authoring::Change& change) {
        const auto* edited = change.edited();
        if (!edited) return;
        change.set(search_, *edited);
        if (edited->text != search_.read().text)
            change.on_accept([this, text = edited->text] { submit_(workbench::SearchPrims{text}); });
    })));
}

authoring::Element PrimPanel::compose() const {
    using kumihimo::Dimension;
    std::vector<authoring::Element> parts{authoring::SearchBox(
        "Search prims", search_, search_command, {.node = {.id = search_id}, .placeholder = "Search prims by name"})};
    if (!summary_.read().empty()) parts.push_back(authoring::Text(summary_, {.id = "prim-summary"}));
    const auto scroll = runtime_.scroll(tree_id).value_or(authoring::ScrollBox{});
    parts.push_back(authoring::Row(
        {authoring::TreeView(
             "Prims", authoring::MultipleSelection{selected_.read()}, items_.read(),
             {.node = {.id = tree_id, .style = {.width = Dimension::points(0), .grow = 1.f}},
              .virtual_rows = authoring::VirtualRows{.layout = runtime_.virtual_layout(tree_id), .estimate = 24}}),
         authoring::VerticalScrollbar("Scroll prims", scroll.viewport.height, scroll.geometry, scroll_,
                                      {.node = {.id = "prims-scrollbar"}, .target = tree_id})},
        {.id = "prims-area", .style = {.height = Dimension::points(0), .grow = 1.f}}));
    return authoring::Column(std::move(parts),
                             {.id = "prim-panel", .style = {.padding = kumihimo::Edges{8, 8, 8, 8}, .gap = 8.f}});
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
            if (row.depth <= kumihimo::max_document_depth && selection.contains(row.path))
                keys.push_back(row.path.GetString());
    // Selecting several rows must not scroll away from the one that was clicked.
    const bool reveal = !keys.empty() && (searched || (selected && selection.size() == 1));
    take(runtime_.update([&](authoring::Change& change) {
        if (rows != rows_) {
            std::size_t at = 0;
            change.set(items_, authoring::share_rows(tree_items(rows->rows, at, 1)));
            change.set(summary_, describe(*rows));
        }
        if (reveal) change.reveal_item(tree_id, keys.front());
        change.set(selected_, keys);
        // Something other than typing changed the search, such as opening another stage.
        if (edited) change.set(search_, take(runtime_.text_edit_state(rows->search)));
    }));
    rows_ = rows;
    selection_ = workbench.selection();
    return true;
}

bool PrimPanel::take_input(const kumihimo::InputEvent& event) {
    using namespace kumihimo;
    std::visit(
        [this](const auto& data) {
            if constexpr (requires { data.modifiers; }) modifiers_ = data.modifiers;
        },
        event.data);
    if (search_.read().text.empty()) return false;
    if (const auto* key = std::get_if<KeyDown>(&event.data);
        key && key->key == Key::escape && key->modifiers == Modifiers{} && runtime_.focused() == search_id) {
        submit_(workbench::SearchPrims{});
        return true;
    }
    // The runtime focuses the box for a press on its clear part, but leaves clearing to the application.
    if (const auto* press = std::get_if<PointerDown>(&event.data); press && press->button == PointerButton::primary) {
        const auto shown = runtime_.presentation();
        const auto clear = shown.tree.find(std::string(search_id) + "-clear");
        const auto& boxes = shown.layout.boxes;
        const auto box = std::ranges::find_if(boxes, [&](const LayoutBox& each) { return each.node == clear; });
        if (clear && box != boxes.end() && box->contains(press->position)) submit_(workbench::SearchPrims{});
    }
    return false;
}

void PrimPanel::select(const authoring::Change& change) {
    const auto path = requested_prim(change);
    if (path.IsEmpty() || !rows_) return;
    const auto key = path.GetString();
    const bool person =
        change.source() == kumihimo::CommandSource::pointer || change.source() == kumihimo::CommandSource::keyboard;
    const auto gesture = person ? kumihimo::selection_gesture(modifiers_) : kumihimo::SelectionGesture::replace;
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
