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
    // the runtime handles input, so it must only keep the command, for execution afterwards. The view is
    // apps/kumi-usd/views/prims.kumihimo.
    PrimPanel(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, Submit);
    PrimPanel(const PrimPanel&) = delete;
    PrimPanel& operator=(const PrimPanel&) = delete;

    // Call while the runtime composes. Reads only the runtime, and fills the height it is given.
    kumihimo::authoring::Element compose() const;
    // Shows the workbench's current state. False if the panel already did, or if the window leaves it out: it then
    // catches up when it is back.
    bool show(const workbench::Workbench&);

private:
    void select(const kumihimo::authoring::Change&);
    void toggle(const kumihimo::authoring::Change&);
    // Shows or hides the prim of a cell, or its guides, and with it the other selected prims if it is one of them.
    void toggle_visibility(const kumihimo::authoring::Change&);
    void toggle_guides(const kumihimo::authoring::Change&);
    // Opens the menu of a cell with a draw mode, and carries out its choice for the same prims as those above.
    void open_draw_modes(kumihimo::authoring::Change&);
    void choose_draw_mode(kumihimo::authoring::Change&);
    void offer_draw_modes(kumihimo::authoring::Change&, const workbench::PrimRow&);
    pxr::SdfPathVector with_selection(const pxr::SdfPath&) const;

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    kumihimo::authoring::ViewScope placed_;
    Submit submit_;
    // What the workbench had when it was last shown.
    std::shared_ptr<const workbench::PrimRows> rows_;
    pxr::SdfPathVector selection_;
    std::optional<std::string> anchor_; // The row that a range selection starts from.
    kumihimo::Signal<kumihimo::authoring::SharedRows<kumihimo::authoring::TreeTableRow>> items_;
    kumihimo::Signal<std::vector<std::string>> selected_; // Only keys of `items_`.
    kumihimo::Signal<kumihimo::TextEditState> search_;
    kumihimo::Signal<std::string> summary_; // Of a search; empty without one.
    pxr::SdfPath draw_mode_prim_;           // Whose menu was opened last.
    kumihimo::Signal<bool> draw_modes_open_;
    kumihimo::Signal<std::string> draw_mode_cell_; // Of that prim.
    kumihimo::Signal<std::string> draw_mode_;
    kumihimo::Signal<bool> draw_mode_edited_;
    float names_;                                                // The width that the names need.
    kumihimo::Signal<kumihimo::authoring::ColumnWidths> widths_; // Of the columns that a person resized.
    kumihimo::Signal<float> width_;                              // What the table needs for all columns.
};

} // namespace kumiusd::ui
