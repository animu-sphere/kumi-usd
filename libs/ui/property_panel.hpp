#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <memory>
#include <string>
#include <vector>

namespace kumiusd::ui {

// The attributes and relationships of the selected prim, with their values at the current time. Only shows the
// workbench's state, and requests no commands. Rows are identified by property name.
class PropertyPanel {
public:
    // Registers the panel's states and commands, so construct it before the runtime mounts. The view is
    // apps/kumi-usd/views/properties.kumihimo.
    PropertyPanel(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView);
    PropertyPanel(const PropertyPanel&) = delete;
    PropertyPanel& operator=(const PropertyPanel&) = delete;

    // Call while the runtime composes. Reads only the runtime, and fills the height it is given.
    kumihimo::authoring::Element compose() const;
    // The styles of its view. Add them to the runtime's sheet, which by itself has only those of the view it mounts.
    kumihimo::StyleSheet sheet() const;
    // Shows the workbench's current state. False if the panel already did.
    bool show(const workbench::Workbench&);

private:
    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    kumihimo::authoring::ViewScope placed_;
    std::shared_ptr<const workbench::PropertyRows> rows_; // What the workbench had when it was last shown.
    kumihimo::Signal<std::vector<kumihimo::authoring::ViewRecord>> records_;
    kumihimo::Signal<std::string> summary_; // The prim's path, or why there is none.
};

} // namespace kumiusd::ui
