#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace kumiusd::ui {

// OpenUSD's debug flags, grouped by the part of their names before the first underscore, as in usdview. Requests a
// command for each flag that a person turns on or off, which applies at once.
class DebugFlagsDialog {
public:
    using Submit = std::function<void(workbench::Command)>;

    // Construct it before the runtime mounts. `submit` is called while the runtime handles input. The view is
    // apps/kumi-usd/views/debug_flags.kumihimo.
    DebugFlagsDialog(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, Submit);
    DebugFlagsDialog(const DebugFlagsDialog&) = delete;
    DebugFlagsDialog& operator=(const DebugFlagsDialog&) = delete;

    // Call while the runtime composes.
    kumihimo::authoring::Element compose() const;
    void open(kumihimo::authoring::Change&);
    bool is_open() const { return open_.read(); }
    // Shows the flags as they are now, whoever set them. False if nothing changed or the dialog is closed.
    bool show();

private:
    using Tree = kumihimo::authoring::SharedRows<kumihimo::authoring::TreeTableRow>;
    void activate(const kumihimo::authoring::Change&);
    Tree tree() const;

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    kumihimo::authoring::ViewScope placed_;
    Submit submit_;
    std::vector<workbench::DebugFlag> flags_; // As last shown.
    std::set<std::string> expanded_;          // Groups.
    bool regrouped_ = false;                  // Since then.
    kumihimo::Signal<bool> open_;
    kumihimo::Signal<Tree> items_;
};

} // namespace kumiusd::ui
