#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace kumiusd::ui {

// The menu bar over the viewport: the renderer, how the scene is shown, what a click selects, and the camera. Shows the workbench's
// settings, and changes them only by submitting commands. Also takes the keys that its items show, except those that
// also work elsewhere in the window.
class ViewMenu {
public:
    using Submit = std::function<void(workbench::Command)>;
    // What a person wants of the image in the view, which the workbench does not have.
    enum class ImageRequest { copy, save };
    using Request = std::function<void(ImageRequest)>;
    using OpenSettings = std::function<void(kumihimo::authoring::Change&)>; // All of the renderer's, in a dialog.

    // Construct it before the runtime mounts. `submit` and `request` are called while the runtime handles input, so they
    // must only keep what they are given, for execution afterwards. `camera_panel` is whether that is open. The view is apps/kumi-usd/views/view_menu.kumihimo.
    ViewMenu(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, Submit submit, Request request,
             OpenSettings open_settings, kumihimo::Signal<bool> camera_panel);
    ViewMenu(const ViewMenu&) = delete;
    ViewMenu& operator=(const ViewMenu&) = delete;

    // Call while the runtime composes. Reads only the runtime.
    kumihimo::authoring::Element compose() const;
    // Shows the workbench's current state. False if the menu already did.
    bool show(const workbench::Workbench&);
    // Submits what a key asks for: Ctrl with a digit chooses a shading mode, with = or + raises the complexity and
    // with - lowers it, with B shows bounding boxes or hides them, and with D the heads-up display, with P pauses the
    // renderer or lets it go on, and with \ stops it or starts it again. Give it every event after the runtime, with
    // what the runtime made of it.
    void handle(const kumihimo::InputEvent&, const kumihimo::authoring::RuntimeUpdate&, const workbench::Workbench&);

    // The key of the open menu; empty while all are closed.
    std::string open_menu() const { return open_.read(); }
    void close(kumihimo::authoring::Change&);

private:
    void toggle(const std::string& setting);
    void step_complexity(int by);

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    Submit submit_;
    // What the workbench had when it was last shown.
    workbench::DisplaySettings display_;
    bool prim_info_ = false;
    std::shared_ptr<const pxr::SdfPathVector> cameras_;
    pxr::SdfPath selected_camera_;
    kumihimo::Signal<std::string> open_;
    kumihimo::Signal<std::vector<std::string>> submenus_; // The open one, if any.
    // By their names in the view.
    std::map<std::string, kumihimo::Signal<std::string>> texts_;
    std::map<std::string, kumihimo::Signal<bool>> switches_;
    using Records = std::vector<kumihimo::authoring::ViewRecord>;
    kumihimo::Signal<Records> camera_items_;
    // The renderers, and of the one in use the outputs and those of its settings that are on or off.
    kumihimo::Signal<Records> renderer_items_, output_items_, flag_items_;
};

} // namespace kumiusd::ui
