#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kumiusd::ui {

// The metadata, layer stack and composition of the selected property or prim, in a tab each, and the variant sets of the
// prim. Shows the workbench's state, and requests commands to switch variants. Which tab is shown is the panel's own.
class InspectorPanel {
public:
    using Submit = std::function<void(workbench::Command)>;

    // Registers the panel's states and commands, so construct it before the runtime mounts. `submit` is called while
    // the runtime handles input, so it must only keep the command, for execution afterwards. The view is
    // apps/kumi-usd/views/inspector.kumihimo.
    InspectorPanel(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, Submit);
    InspectorPanel(const InspectorPanel&) = delete;
    InspectorPanel& operator=(const InspectorPanel&) = delete;

    // Call while the runtime composes. Reads only the runtime, and fills the height it is given.
    kumihimo::authoring::Element compose() const;
    // Shows the workbench's current state in the current tab, which is all that is read. False if the panel already did.
    bool show(const workbench::Workbench&);

private:
    using Items = kumihimo::Signal<kumihimo::authoring::SharedRows<kumihimo::authoring::TableRow>>;
    // What there is to choose from. The compositions read only this.
    struct Variants {
        std::vector<workbench::VariantSetRow> sets;
        bool editable = false;
        bool operator==(const Variants&) const = default;
    };
    kumihimo::authoring::Element compose_variants() const;
    void choose(kumihimo::authoring::Change&);
    void scroll_to_top(const char* id, kumihimo::authoring::Change&);
    bool show_metadata(const workbench::Workbench&);
    bool show_layers(const workbench::Workbench&);
    bool show_composition(const workbench::Workbench&);

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    Submit submit_;
    kumihimo::authoring::ViewScope placed_;
    kumihimo::Signal<std::string> section_; // The key of the current tab.
    // What the workbench had when each tab was last shown.
    std::shared_ptr<const workbench::PropertyRows> properties_;
    std::shared_ptr<const workbench::MetadataRows> metadata_;
    std::shared_ptr<const workbench::LayerRows> layers_;
    std::shared_ptr<const workbench::CompositionRows> composition_;
    Items metadata_items_, layer_items_, composition_items_;
    kumihimo::Signal<bool> layers_offset_, layers_opinion_; // Whether these columns are shown.
    kumihimo::Signal<std::string> opinion_;
    kumihimo::Signal<Variants> variants_;
    kumihimo::Signal<std::string> open_; // The variant set whose list is open. Empty for none.
    kumihimo::Signal<bool> has_variants_, variants_scroll_;
};

} // namespace kumiusd::ui
