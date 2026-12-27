#include <ui/dispatch.hpp>
#include <ui/property_panel.hpp>
#include <algorithm>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::PropertyRow;
using workbench::VariantSetRow;

namespace {

constexpr auto table_id = "properties", variants_id = "variants"; // In the view.
// More variant sets than these scroll, so that they leave room for the table.
constexpr std::size_t shown_sets = 4;
constexpr float set_height = 32, set_gap = 4;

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

// Variants cannot have these names.
constexpr auto none = "(none)", reset = "(reset)";

std::string control(const VariantSetRow& set) { return "variant-" + set.name; }

std::vector<authoring::ComboBoxOption> options(const VariantSetRow& set) {
    std::vector<authoring::ComboBoxOption> result;
    const auto add = [&](const std::string& key, const std::string& label, bool disabled = false) {
        result.push_back({.key = key, .label = label, .action = "variants.choose", .disabled = disabled});
    };
    // The box shows the selection, so there is an option for it in any case.
    if (set.selection.empty())
        add(none, "(none)", true);
    else if (std::ranges::find(set.variants, set.selection) == set.variants.end())
        add(set.selection, set.selection + " (missing)", true);
    for (const auto& variant : set.variants) add(variant, variant);
    if (set.in_session) add(reset, "Reset to the files' selection");
    return result;
}

std::string summarize(const workbench::PropertyRows& rows, std::size_t selected) {
    if (!rows.prim.IsEmpty()) return rows.prim.GetString();
    return selected > 1 ? std::to_string(selected) + " prims selected" : "No prim selected";
}

} // namespace

PropertyPanel::PropertyPanel(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)),
      items_(runtime.state("property-items", authoring::share_rows(std::vector<authoring::TableRow>{}))),
      variants_(runtime.state("variants", Variants{})), open_(runtime.state("open-variants", std::string())),
      variants_scroll_(runtime.state("variants-scroll", false)),
      summary_(runtime.state("property-summary", std::string())) {
    // The runtime scrolls by itself; the command only accepts it.
    view_.command("properties.scroll",
                  take(runtime.command(
                      authoring::Command("properties.scroll", "Scroll properties").run([](authoring::Change&) {}))));
    const auto command = [&](const char* id, const char* label, std::function<void(authoring::Change&)> run) {
        take(runtime.command(authoring::Command(id, label).run(std::move(run))));
    };
    command("variants.toggle", "Show or hide variants", [this](authoring::Change& change) {
        for (const auto& set : variants_.read().sets)
            if (change.control() == control(set)) change.set(open_, open_.read() == set.name ? "" : set.name);
    });
    command("variants.choose", "Select variant", [this](authoring::Change& change) { choose(change); });
    view_.bind("variants_scroll", variants_scroll_);
    view_.element("variants", [this] { return compose_variants(); });
    view_.data("rows", authoring::Value<authoring::SharedRows<authoring::TableRow>>(items_)).value("summary", summary_);
    // The runtime supplies these to the view it mounts, but not to one placed in it.
    placed_.scroll_boxes([&runtime](std::string_view id) { return runtime.scroll(id); })
        .virtual_layouts([&runtime](std::string_view id) { return runtime.virtual_layout(id); });
}

authoring::Element PropertyPanel::compose() const { return take(view_.compose(placed_)); }

authoring::Element PropertyPanel::compose_variants() const {
    const auto& [sets, editable] = variants_.read();
    // The columns are those of the table below.
    const auto column = [](float share) {
        return kumihimo::StyleDeclarations{.width = kumihimo::Dimension::points(0), .grow = share};
    };
    std::vector<authoring::Element> rows;
    for (const auto& set : sets) {
        const auto label = set.name + " variant";
        std::vector<authoring::Element> cells;
        cells.push_back(authoring::Text(label, {.style = column(2)}));
        if (set.variants.empty()) {
            cells.push_back(
                authoring::Text(set.selection + " (no such variant set)", {.id = control(set), .style = column(3)}));
        } else {
            auto box = authoring::ComboBox(label, set.selection.empty() ? none : set.selection, options(set),
                                           "variants.toggle",
                                           {.node = {.id = control(set), .style = column(3)},
                                            .open = editable && open_.read() == set.name,
                                            .disabled = !editable});
            cells.push_back(std::move(box.field));
            cells.push_back(std::move(box.list));
        }
        rows.push_back(
            authoring::Row(std::move(cells), {.style = {.align = kumihimo::Align::center, .min_height = set_height}}));
    }
    auto style = column(1);
    style.gap = set_gap;
    style.max_height = shown_sets * (set_height + set_gap) - set_gap;
    style.overflow = kumihimo::Overflow::scroll;
    return authoring::Column(std::move(rows), {.id = variants_id, .style = style});
}

void PropertyPanel::choose(authoring::Change& change) {
    for (const auto& set : variants_.read().sets)
        for (const auto& option : options(set)) {
            if (change.control() != control(set) + "-option-" + option.key) continue;
            change.set(open_, std::string());
            return submit_(workbench::SetVariant{rows_->prim, set.name, option.key == reset ? "" : option.key});
        }
}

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
        change.set(variants_, Variants{rows->variant_sets, !rows->in_instance});
        change.set(variants_scroll_, rows->variant_sets.size() > shown_sets);
        change.set(summary_, summary);
        if (other) {
            change.set(open_, std::string());
            change.scroll(table_id, {0, 0});
            change.scroll(variants_id, {0, 0});
        }
    }));
    rows_ = rows;
    return true;
}

} // namespace kumiusd::ui
