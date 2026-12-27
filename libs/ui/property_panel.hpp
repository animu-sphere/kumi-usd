#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kumiusd::ui {

// The variant sets of the selected prim, and its attributes and relationships with their values at the current time.
// Shows the workbench's state, and requests commands to switch variants. Rows are identified by property name.
class PropertyPanel {
public:
    using Submit = std::function<void(workbench::Command)>;

    // Registers the panel's states and commands, so construct it before the runtime mounts. The view is
    // apps/kumi-usd/views/properties.kumihimo.
    PropertyPanel(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, Submit);
    PropertyPanel(const PropertyPanel&) = delete;
    PropertyPanel& operator=(const PropertyPanel&) = delete;

    // Call while the runtime composes. Reads only the runtime, and fills the height it is given.
    kumihimo::authoring::Element compose() const;
    // Shows the workbench's current state. False if the panel already did.
    bool show(const workbench::Workbench&);

private:
    // What there is to choose from. The compositions read only this.
    struct Variants {
        std::vector<workbench::VariantSetRow> sets;
        bool editable = false;
        bool operator==(const Variants&) const = default;
    };
    kumihimo::authoring::Element compose_variants() const;
    void choose(kumihimo::authoring::Change&);

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    Submit submit_;
    kumihimo::authoring::ViewScope placed_;
    std::shared_ptr<const workbench::PropertyRows> rows_; // What the workbench had when it was last shown.
    kumihimo::Signal<kumihimo::authoring::SharedRows<kumihimo::authoring::TableRow>> items_;
    kumihimo::Signal<Variants> variants_;
    kumihimo::Signal<std::string> open_;     // The variant set whose list is open. Empty for none.
    kumihimo::Signal<bool> variants_scroll_; // There are more than fit.
    kumihimo::Signal<std::string> summary_;  // The prim's path, or why there is none.
};

} // namespace kumiusd::ui
