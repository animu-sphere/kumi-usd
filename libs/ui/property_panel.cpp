#include <ui/dispatch.hpp>
#include <ui/property_panel.hpp>
#include <algorithm>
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

std::string summarize(const workbench::PropertyRows& rows, const workbench::Workbench& workbench) {
    if (!rows.prim.IsEmpty()) {
        auto text = rows.prim.GetString();
        const auto found = workbench.selected_instances().find(rows.prim);
        if (found == workbench.selected_instances().end()) return text;
        constexpr std::size_t limit = 6;
        text += found->second.size() == 1 ? ", instance " : ", instances ";
        std::size_t listed = 0;
        for (const auto index : found->second) {
            if (listed == limit) return text + ", ... (" + std::to_string(found->second.size()) + ")";
            text += (listed++ ? ", " : "") + std::to_string(index);
        }
        return text;
    }
    const auto selected = workbench.selection().size();
    return selected > 1 ? std::to_string(selected) + " prims selected" : "No prim selected";
}

} // namespace

PropertyPanel::PropertyPanel(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)),
      items_(runtime.state("property-items", authoring::share_rows(std::vector<authoring::TableRow>{}))),
      selected_(runtime.state("selected_property", std::string())),
      summary_(runtime.state("property-summary", std::string())) {
    // The runtime scrolls by itself; the command only accepts it.
    view_.command("properties.scroll",
                  take(runtime.command(
                      authoring::Command("properties.scroll", "Scroll properties").run([](authoring::Change&) {}))));
    (void)runtime.on_accept(selected_, [this](const std::string& name) {
        if (name != shown_) submit_(workbench::SelectProperty{name});
    });
    view_.data("rows", authoring::Value<authoring::SharedRows<authoring::TableRow>>(items_))
        .value("summary", summary_)
        .bind("selected", selected_)
        .bind("widths", runtime.state("property_widths", authoring::ColumnWidths{}));
    // The runtime supplies these to the view it mounts, but not to one placed in it.
    placed_.scroll_boxes([&runtime](std::string_view id) { return runtime.scroll(id); })
        .virtual_layouts([&runtime](std::string_view id) { return runtime.virtual_layout(id); });
}

authoring::Element PropertyPanel::compose() const { return take(view_.compose(placed_)); }

bool PropertyPanel::show(const workbench::Workbench& workbench) {
    if (!placed(runtime_, table_id)) return false;
    const auto rows = workbench.property_rows();
    const auto summary = summarize(*rows, workbench);
    const auto& selected = workbench.property();
    if (rows == rows_ && summary == summary_.read() && selected == selected_.read()) return false;
    const bool other = rows_ && rows->prim != rows_->prim;
    shown_ = selected; // Before the update, which must not take the workbench's own selection for a person's.
    take(runtime_.update([&](authoring::Change& change) {
        // Shared rows equal only their own copies, so the same ones again would be taken in as new.
        if (!rows_ || rows->rows != rows_->rows) {
            std::vector<authoring::TableRow> items;
            // The cells are in the order of the view's columns.
            for (const auto& row : rows->rows) items.push_back({.key = row.name, .cells = {row.name, describe(row)}});
            change.set(items_, authoring::share_rows(std::move(items)));
        }
        change.set(selected_, selected);
        change.set(summary_, summary);
        if (other) change.scroll(table_id, {0, 0});
    }));
    rows_ = rows;
    return true;
}

} // namespace kumiusd::ui
