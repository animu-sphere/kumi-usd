#include <workbench/workbench.hpp>
#include "stage_queries.hpp"
#include <cmath>
#include <optional>
#include <utility>
#include <variant>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

Result Workbench::run(const UseCamera& command) {
    if (command.camera.IsEmpty()) {
        use(free_camera());
        return succeeded();
    }
    if (!has_camera(stage(), command.camera))
        return refused("The stage has no camera at <" + command.camera.GetString() + ">");
    session_.scene_camera = command.camera;
    return succeeded();
}

Result Workbench::run(const OrbitCamera& command) {
    if (!std::isfinite(command.left) || !std::isfinite(command.up)) return refused("An angle is not a finite number");
    auto camera = free_camera();
    camera.orbit(command.left, command.up);
    use(std::move(camera));
    return succeeded();
}

Result Workbench::run(const PanCamera& command) {
    if (!std::isfinite(command.right) || !std::isfinite(command.up))
        return refused("A distance is not a finite number");
    auto camera = free_camera();
    camera.pan(command.right, command.up);
    use(std::move(camera));
    return succeeded();
}

Result Workbench::run(const ZoomCamera& command) {
    if (!std::isfinite(command.factor) || command.factor <= 0)
        return refused("The zoom factor is not a finite number above zero");
    auto camera = free_camera();
    camera.zoom(command.factor, stage_bounds());
    use(std::move(camera));
    return succeeded();
}

Result Workbench::run(const FrameSelection&) {
    const auto& selection = session_.selection;
    const auto sphere = selection.empty()
                            ? stage_bounds()
                            : bounds(stage(), selection, session_.time, display_.purposes, session_.instances);
    if (!sphere) return refused("The selected prims draw nothing that could be framed");
    session_.former_view = view();
    auto camera = free_camera();
    camera.frame(*sphere);
    use(std::move(camera));
    return succeeded();
}

Result Workbench::run(const ToggleFramedView&) {
    if (!has_former_view()) return refused("There is no view from before a framing or a reset to return to");
    auto former = *std::exchange(session_.former_view, view());
    if (const auto* camera = std::get_if<SdfPath>(&former)) {
        session_.scene_camera = *camera;
        return succeeded();
    }
    auto& camera = std::get<FreeCamera>(former);
    if (display_.aspect) camera.set_aspect(*display_.aspect); // It may have been locked since.
    free_camera_ = std::move(camera);
    session_.scene_camera = {};
    return succeeded();
}

Result Workbench::run(const ResetCamera&) {
    session_.former_view = view();
    session_.scene_camera = has_camera(stage(), session_.first_camera) ? session_.first_camera : SdfPath();
    stage_bounds_.reset(); // The stage may have moved on since.
    free_camera_.reset();
    return succeeded();
}

Result Workbench::run(const SetFieldOfView& command) {
    if (!(command.degrees >= least_fov && command.degrees <= greatest_fov))
        return refused("The field of view is not between 0.1 and 179 degrees");
    auto camera = free_camera();
    if (!camera.set_fov(command.degrees)) return refused("An orthographic camera has no field of view");
    use(std::move(camera));
    display_.fov = command.degrees;
    return succeeded();
}

Result Workbench::run(const SetClipping& command) {
    const auto& [automatic, near_plane, far_plane] = command.clipping;
    for (const auto& plane : {near_plane, far_plane})
        if (plane && !(*plane >= nearest_plane && *plane <= farthest_plane))
            return refused("The distance of a clipping plane is not between 0.000001 and 1,000,000,000,000");
    if (near_plane && far_plane && !(float(*near_plane) < float(*far_plane))) // As a camera has them.
        return refused("The near clipping plane is not nearer than the far one");
    use(free_camera());
    display_.clipping = command.clipping;
    return succeeded();
}

Result Workbench::run(const LockAspect& command) {
    if (command.ratio && !(*command.ratio >= least_aspect && *command.ratio <= greatest_aspect))
        return refused("The aspect ratio is not between 0.01 and 100");
    auto camera = free_camera();
    if (command.ratio) camera.set_aspect(*command.ratio);
    use(std::move(camera));
    display_.aspect = command.ratio;
    if (command.ratio && display_.guides.mask == CameraMask::none) display_.guides.mask = CameraMask::full;
    return succeeded();
}

Result Workbench::run(const ShowCameraGuides& command) {
    display_.guides = command.guides;
    return succeeded();
}

} // namespace kumiusd::workbench
