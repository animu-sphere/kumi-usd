#pragma once

#include <ui/number_field.hpp>
#include <workbench/workbench.hpp>
#include <functional>
#include <string>

namespace kumiusd::ui {

// The free camera's field of view, aspect ratio and clipping planes, as in usdview's dialog Adjust Free Camera. Floats
// over the window without blocking it, so the camera can be moved meanwhile. Changes apply at once, by commands.
class CameraPanel {
public:
    using Submit = std::function<void(workbench::Command)>;

    // Construct it before the runtime mounts. `submit` is called while the runtime handles input. The view is
    // apps/kumi-usd/views/camera_panel.kumihimo.
    CameraPanel(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, Submit);
    CameraPanel(const CameraPanel&) = delete;
    CameraPanel& operator=(const CameraPanel&) = delete;

    // Call while the runtime composes.
    kumihimo::authoring::Element compose() const;
    // Whether it is open. Others may open and close it.
    const kumihimo::Signal<bool>& open() const { return open_; }
    // Shows the camera in use, except in a field that is being typed into. False if nothing changed that the panel shows.
    bool show(const workbench::Workbench&);

private:
    // Puts the panel at the left of the view when it first opens. From then on only a person moves it.
    bool place();
    // Submits the clipping planes with one of them given or, without a distance, not given.
    void give(std::optional<double> workbench::Clipping::* plane, std::optional<double> distance);

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    kumihimo::authoring::ViewScope placed_;
    Submit submit_;
    // What the workbench had when it was last shown.
    workbench::Clipping clipping_;
    double near_shown_ = 0, far_shown_ = 0, aspect_shown_ = 1;
    kumihimo::Signal<bool> open_, perspective_, near_given_, far_given_, aspect_locked_;
    NumberField fov_, near_, far_, aspect_;
};

} // namespace kumiusd::ui
