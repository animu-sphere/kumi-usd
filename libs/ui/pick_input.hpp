#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace kumiusd::ui {

// Selects what is clicked in the viewport, as usdview does, and tells what is under the pointer. A left click without Alt
// selects by the workbench's pick mode. With Shift it adds to the selection, and with Control it toggles. A click on the
// background clears the selection.
class PickInput {
public:
    using Submit = std::function<void(workbench::Command)>;
    // What the viewport shows at a position in it, from 0 to 1 and from its upper left corner.
    using Pick = std::function<std::optional<workbench::Hit>(double x, double y)>;

    // Whether `Pick` can tell now. Otherwise, a click changes nothing.
    using CanPick = std::function<bool()>;

    // `viewport` is as for CameraInput. Both can get the same events.
    PickInput(const kumihimo::authoring::Runtime& runtime, std::string viewport, CanPick can_pick, Pick pick,
              Submit submit)
        : runtime_(runtime), viewport_(std::move(viewport)), can_pick_(std::move(can_pick)), pick_(std::move(pick)),
          submit_(std::move(submit)) {}

    // Give it every event after the runtime, with what the runtime made of it.
    void handle(const kumihimo::InputEvent&, const kumihimo::authoring::RuntimeUpdate&, const workbench::Workbench&);
    // About the prim under the pointer, while the workbench wants it shown and no button is held. Call once in each
    // turn of the main loop, because picking is slower than the pointer. Picks again only after the pointer, the stage
    // or that wish changed.
    const std::vector<std::string>& under_pointer(const workbench::Workbench&);

private:
    // From 0 to 1, and nothing outside the viewport.
    std::optional<kumihimo::Point> position_in_view(kumihimo::Point) const;

    const kumihimo::authoring::Runtime& runtime_;
    std::string viewport_;
    CanPick can_pick_;
    Pick pick_;
    Submit submit_;
    std::optional<kumihimo::Point> pointer_; // Over the scene, and not over a control on it. Nothing during a press.
    unsigned held_ = 0;                      // The buttons, one bit each.
    // `lines_` must be read again, or else they are for this wish and revision of the workbench.
    bool outdated_ = true, shown_ = false;
    workbench::Revision revision_ = 0;
    std::vector<std::string> lines_;
};

} // namespace kumiusd::ui
