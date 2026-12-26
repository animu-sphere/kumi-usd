#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace kumiusd::ui {

// The prim tree with its search box. Shows the workbench's rows and selection, and changes them only by submitting
// commands. Rows are identified by prim path.
class PrimPanel {
public:
    using Submit = std::function<void(workbench::Command)>;

    // Registers the panel's states and commands, so construct it before the runtime mounts. `submit` is called while
    // the runtime handles input, so it must only keep the command, for execution afterwards.
    PrimPanel(kumihimo::authoring::Runtime&, Submit);
    PrimPanel(const PrimPanel&) = delete;
    PrimPanel& operator=(const PrimPanel&) = delete;

    // Call in the runtime's composition function. Fills the height it is given.
    kumihimo::authoring::Element compose() const;
    // Shows the workbench's current state. False if the panel already did.
    bool show(const workbench::Workbench&);
    // Give it every event before the runtime. True if the panel took it, and the runtime must not get it.
    bool take_input(const kumihimo::InputEvent&);

private:
    void select(const kumihimo::authoring::Change&);
    void toggle(const kumihimo::authoring::Change&);

    kumihimo::authoring::Runtime& runtime_;
    Submit submit_;
    // What the workbench had when it was last shown.
    std::shared_ptr<const workbench::PrimRows> rows_;
    pxr::SdfPathVector selection_;
    std::optional<std::string> anchor_; // The row that a range selection starts from.
    kumihimo::Modifiers modifiers_;     // Of the last key or pointer event.
    kumihimo::Signal<kumihimo::authoring::SharedRows<kumihimo::authoring::TreeItem>> items_;
    kumihimo::Signal<std::vector<std::string>> selected_; // Only keys of `items_`.
    kumihimo::Signal<kumihimo::TextEditState> search_;
    kumihimo::Signal<std::string> summary_; // Of a search; empty without one.
    kumihimo::authoring::CommandHandle scroll_;
};

} // namespace kumiusd::ui
