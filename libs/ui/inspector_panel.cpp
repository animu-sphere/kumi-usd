#include <ui/dispatch.hpp>
#include <ui/inspector_panel.hpp>
#include <algorithm>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::CompositionRow;
using workbench::LayerRow;
using workbench::VariantSetRow;

namespace {

constexpr auto variants_id = "variants"; // In the view, as the keys of the tabs and the IDs of their tables.
constexpr auto metadata_id = "metadata", layers_id = "layers", composition_id = "composition";
// More variant sets than these scroll, so that they leave room for the table.
constexpr std::size_t shown_sets = 2;
constexpr float set_height = 32, set_gap = 4;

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

authoring::SharedRows<authoring::TableRow> no_rows() {
    return authoring::share_rows(std::vector<authoring::TableRow>{});
}

// Rows that are only told apart by their place.
template<class Row, class Cells>
authoring::SharedRows<authoring::TableRow> items(const std::vector<Row>& rows, const Cells& cells) {
    std::vector<authoring::TableRow> result;
    for (const auto& row : rows) result.push_back({.key = std::to_string(result.size()), .cells = cells(row)});
    return authoring::share_rows(std::move(result));
}

// Shows how deep a row lies.
std::string indent(std::size_t depth) { return std::string(depth * 4, ' '); }

std::string describe(const LayerRow& row) {
    return indent(row.depth) + row.layer +
           (row.state == LayerRow::State::muted     ? " (muted)"
            : row.state == LayerRow::State::missing ? " (missing)"
                                                    : "");
}

const char* describe_opinion(const CompositionRow& row) {
    return !row.has_opinion ? "no" : row.contributes ? "yes" : "yes, unused";
}

} // namespace

InspectorPanel::InspectorPanel(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)),
      section_(runtime.state("inspector_section", std::string(metadata_id))),
      metadata_items_(runtime.state("metadata-items", no_rows())),
      layer_items_(runtime.state("layer-items", no_rows())),
      composition_items_(runtime.state("composition-items", no_rows())),
      layers_offset_(runtime.state("layers-offset", false)), layers_opinion_(runtime.state("layers-opinion", false)),
      opinion_(runtime.state("layers-opinion-label", std::string("Value"))),
      variants_(runtime.state("variants", Variants{})), open_(runtime.state("open-variants", std::string())),
      has_variants_(runtime.state("has-variants", false)), variants_scroll_(runtime.state("variants-scroll", false)) {
    // The runtime scrolls by itself; the command only accepts it.
    view_.command("inspector.scroll",
                  take(runtime.command(
                      authoring::Command("inspector.scroll", "Scroll inspector").run([](authoring::Change&) {}))));
    const auto command = [&](const char* id, const char* label, std::function<void(authoring::Change&)> run) {
        take(runtime.command(authoring::Command(id, label).run(std::move(run))));
    };
    command("variants.toggle", "Show or hide variants", [this](authoring::Change& change) {
        for (const auto& set : variants_.read().sets)
            if (change.control() == control(set)) change.set(open_, open_.read() == set.name ? "" : set.name);
    });
    command("variants.choose", "Select variant", [this](authoring::Change& change) { choose(change); });
    using Rows = authoring::Value<authoring::SharedRows<authoring::TableRow>>;
    view_.bind("section", section_)
        .bind("has_variants", has_variants_)
        .bind("variants_scroll", variants_scroll_)
        .bind("layers_offset", layers_offset_)
        .bind("layers_opinion", layers_opinion_);
    view_.value("opinion", opinion_);
    view_.element("variants", [this] { return compose_variants(); });
    view_.data("metadata", Rows(metadata_items_))
        .data("layers", Rows(layer_items_))
        .data("composition", Rows(composition_items_));
    // The runtime supplies these to the view it mounts, but not to one placed in it.
    placed_.scroll_boxes([&runtime](std::string_view id) { return runtime.scroll(id); })
        .virtual_layouts([&runtime](std::string_view id) { return runtime.virtual_layout(id); });
}

authoring::Element InspectorPanel::compose() const { return take(view_.compose(placed_)); }

authoring::Element InspectorPanel::compose_variants() const {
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

void InspectorPanel::choose(authoring::Change& change) {
    for (const auto& set : variants_.read().sets)
        for (const auto& option : options(set)) {
            if (change.control() != control(set) + "-option-" + option.key) continue;
            change.set(open_, std::string());
            return submit_(workbench::SetVariant{properties_->prim, set.name, option.key == reset ? "" : option.key});
        }
}

// Does nothing for a box that is not shown, which starts at the top anyway.
void InspectorPanel::scroll_to_top(const char* id, authoring::Change& change) {
    if (runtime_.scroll(id)) change.scroll(id, {0, 0});
}

bool InspectorPanel::show(const workbench::Workbench& workbench) {
    const auto section = section_.read();
    if (section == layers_id) return show_layers(workbench);
    if (section == composition_id) return show_composition(workbench);
    return show_metadata(workbench);
}

bool InspectorPanel::show_metadata(const workbench::Workbench& workbench) {
    const auto properties = workbench.property_rows();
    const auto metadata = workbench.metadata_rows();
    if (properties == properties_ && metadata == metadata_) return false;
    const bool other_prim = !properties_ || properties->prim != properties_->prim;
    const bool other = !metadata_ || metadata->object != metadata_->object;
    // They belong to the prim, not to its properties.
    Variants variants{.editable = !properties->in_instance};
    if (metadata->object == properties->prim) variants.sets = properties->variant_sets;
    take(runtime_.update([&](authoring::Change& change) {
        // Shared rows equal only their own copies, so the same ones again would be taken in as new.
        if (!metadata_ || metadata->rows != metadata_->rows)
            change.set(metadata_items_, items(metadata->rows, [](const workbench::MetadataRow& row) {
                           return std::vector{row.name, row.value};
                       }));
        change.set(has_variants_, !variants.sets.empty());
        change.set(variants_scroll_, variants.sets.size() > shown_sets);
        if (other) scroll_to_top(metadata_id, change);
        if (other_prim) {
            change.set(open_, std::string());
            if (!variants.sets.empty()) scroll_to_top(variants_id, change); // Else their box goes away.
        }
        change.set(variants_, std::move(variants));
    }));
    properties_ = properties;
    metadata_ = metadata;
    return true;
}

bool InspectorPanel::show_layers(const workbench::Workbench& workbench) {
    const auto layers = workbench.layer_rows();
    if (layers == layers_) return false;
    const bool other = !layers_ || layers->object != layers_->object;
    if (other || layers->rows != layers_->rows) {
        const bool opinion = !layers->object.IsAbsoluteRootPath();
        // As in usdview, the root always has the column.
        const bool offset =
            !opinion || std::ranges::any_of(layers->rows, [](const LayerRow& row) { return !row.offset.empty(); });
        const auto cells = [&](const LayerRow& row) {
            std::vector cells{describe(row)};
            if (offset) cells.push_back(row.offset);
            if (opinion) cells.insert(cells.end(), {row.path, row.value});
            return cells;
        };
        take(runtime_.update([&](authoring::Change& change) {
            change.set(layer_items_, items(layers->rows, cells));
            change.set(layers_offset_, offset);
            change.set(layers_opinion_, opinion);
            change.set(opinion_, std::string(layers->object.IsPropertyPath() ? "Value" : "Metadata"));
            if (other) scroll_to_top(layers_id, change);
        }));
    }
    layers_ = layers;
    return true;
}

bool InspectorPanel::show_composition(const workbench::Workbench& workbench) {
    const auto composition = workbench.composition_rows();
    if (composition == composition_) return false;
    const bool other = !composition_ || composition->prim != composition_->prim;
    if (other || composition->rows != composition_->rows)
        take(runtime_.update([&](authoring::Change& change) {
            change.set(composition_items_, items(composition->rows, [](const CompositionRow& row) {
                           return std::vector<std::string>{indent(row.depth) + row.layer, row.arc, row.path,
                                                           describe_opinion(row)};
                       }));
            if (other) scroll_to_top(composition_id, change);
        }));
    composition_ = composition;
    return true;
}

} // namespace kumiusd::ui
