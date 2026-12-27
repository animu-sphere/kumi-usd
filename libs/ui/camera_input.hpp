#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <optional>
#include <string>

namespace kumiusd::ui {

// Moves the camera by the mouse in the viewport, as usdview does, and by submitting commands only. With Alt, the left
// button orbits, the middle button or Control with the left one pans, and the right button zooms. The wheel also zooms,
// and F frames the selection.
class CameraInput {
public:
    using Submit = std::function<void(workbench::Command)>;

    // `viewport` is the ID of the control that shows the scene. It, the boxes around it and the texts over it need
    // `pointer_through`, so that the runtime claims only the input that belongs to a control.
    CameraInput(const kumihimo::authoring::Runtime& runtime, std::string viewport, Submit submit)
        : runtime_(runtime), viewport_(std::move(viewport)), submit_(std::move(submit)) {}

    // Give it every event after the runtime, with what the runtime made of it.
    void handle(const kumihimo::InputEvent&, const kumihimo::authoring::RuntimeUpdate&, const workbench::Workbench&);

private:
    enum class Motion { orbit, pan, zoom };
    struct Drag {
        Motion motion;
        kumihimo::PointerId pointer;
        kumihimo::PointerButton button;
        kumihimo::Point last;
    };
    void move(kumihimo::Point, const workbench::Workbench&);

    const kumihimo::authoring::Runtime& runtime_;
    std::string viewport_;
    Submit submit_;
    std::optional<Drag> drag_; // Lasts until its button is released, wherever the pointer goes.
};

} // namespace kumiusd::ui
