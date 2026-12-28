#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <optional>

namespace kumiusd::ui {

// The part of a view with this size that a camera of this aspect ratio is fitted into.
kumihimo::Rect fit_camera(kumihimo::Size view, double aspect);

// Draws the mask, the line and the marks around what the camera is to show, over the image, as usdview does. Takes no
// input.
class CameraFrame {
public:
    // Construct it before the runtime mounts.
    explicit CameraFrame(kumihimo::authoring::Runtime&);

    // Call while the runtime composes, for the first child of the view.
    kumihimo::authoring::Element compose() const;
    // Follows the workbench and the size of the view, in logical units. Call it in each frame, once the size is known and
    // before the UI is drawn. False if nothing changed.
    bool show(const workbench::Workbench&, kumihimo::Size view);

private:
    struct Shown {
        kumihimo::Size view;
        kumihimo::Rect frame;
        workbench::CameraGuides guides;
        bool operator==(const Shown&) const = default;
    };
    kumihimo::authoring::Runtime& runtime_;
    kumihimo::Signal<std::optional<Shown>> shown_; // Nothing to draw nothing.
};

} // namespace kumiusd::ui
