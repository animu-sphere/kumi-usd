#include <ui/dispatch.hpp>
#include <ui/property_panel.hpp>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::PropertyRow;

namespace {

constexpr auto table_id = "properties"; // In the view.

std::string describe(const PropertyRow& row) {
    if (row.relationship) return row.targets.empty() ? "(no targets)" : row.targets;
    const auto connection = row.targets.empty() ? "" : "connected to " + row.targets;
    switch (row.state) {
        case PropertyRow::State::value:
            return row.value + (connection.empty() ? "" : " (" + connection + ")");
        case PropertyRow::State::blocked:
            return "(blocked)" + (connection.empty() ? "" : " " + connection);
        case PropertyRow::State::none:
            break;
    }
    return connection.empty() ? "(no value)" : connection;
}

std::string summarize(const workbench::PropertyRows& rows, std::size_t selected) {
    if (!rows.prim.IsEmpty()) return rows.prim.GetString();
    return selected > 1 ? std::to_string(selected) + " prims selected" : "No prim selected";
}

} // namespace

PropertyPanel::PropertyPanel(authoring::Runtime& runtime, authoring::LoadedView view)
    : runtime_(runtime), view_(std::move(view)),
      items_(runtime.state("property-items", authoring::share_rows(std::vector<authoring::TableRow>{}))),
      summary_(runtime.state("property-summary", std::string())) {
    // The runtime scrolls by itself; the command only accepts it.
    view_.command("properties.scroll",
                  take(runtime.command(
                      authoring::Command("properties.scroll", "Scroll properties").run([](authoring::Change&) {}))));
    view_.data("rows", authoring::Value<authoring::SharedRows<authoring::TableRow>>(items_)).value("summary", summary_);
    // The runtime supplies these to the view it mounts, but not to one placed in it.
    placed_.scroll_boxes([&runtime](std::string_view id) { return runtime.scroll(id); })
        .virtual_layouts([&runtime](std::string_view id) { return runtime.virtual_layout(id); });
}

authoring::Element PropertyPanel::compose() const { return take(view_.compose(placed_)); }

bool PropertyPanel::show(const workbench::Workbench& workbench) {
    const auto rows = workbench.property_rows();
    const auto summary = summarize(*rows, workbench.selection().size());
    if (rows == rows_ && summary == summary_.read()) return false;
    const bool other = rows_ && rows->prim != rows_->prim;
    take(runtime_.update([&](authoring::Change& change) {
        // Shared rows equal only their own copies, so the same ones again would be taken in as new.
        if (!rows_ || rows->rows != rows_->rows) {
            std::vector<authoring::TableRow> items;
            // The cells are in the order of the view's columns.
            for (const auto& row : rows->rows) items.push_back({.key = row.name, .cells = {row.name, describe(row)}});
            change.set(items_, authoring::share_rows(std::move(items)));
        }
        change.set(summary_, summary);
        if (other) change.scroll(table_id, {0, 0});
    }));
    rows_ = rows;
    return true;
}

} // namespace kumiusd::ui
