#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kumiusd::ui {

// The attributes and relationships of the selected prim with their values at the current time. Shows the workbench's
// state, and requests a command to select a property. Rows are identified by property name.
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
    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    Submit submit_;
    kumihimo::authoring::ViewScope placed_;
    std::shared_ptr<const workbench::PropertyRows> rows_; // What the workbench had when it was last shown.
    kumihimo::Signal<kumihimo::authoring::SharedRows<kumihimo::authoring::TableRow>> items_;
    kumihimo::Signal<std::string> selected_; // The name of the selected property. Empty for none.
    std::string shown_;                      // The one that the workbench had when it was last shown.
    kumihimo::Signal<std::string> summary_;  // The prim's path and selected instances, or why there is none.
};

} // namespace kumiusd::ui
