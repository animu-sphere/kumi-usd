#include <workbench/workbench.hpp>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

Result Workbench::run(const SetShading& command) {
    display_.shading = command.shading;
    return succeeded();
}

Result Workbench::run(const SetComplexity& command) {
    display_.complexity = command.complexity;
    return succeeded();
}

Result Workbench::run(const ShowPurposes& command) {
    if (command.purposes == display_.purposes) return succeeded();
    // What comes into view does not move the camera, even if nothing has asked for the view yet.
    if (session_.scene_camera.IsEmpty()) (void)free_camera();
    display_.purposes = command.purposes;
    stage_bounds_.reset();
    return succeeded();
}

Result Workbench::run(const SetLights& command) {
    display_.lights = command.lights;
    return succeeded();
}

Result Workbench::run(const ShowBoundingBoxes& command) {
    display_.boxes = command.boxes;
    return succeeded();
}

Result Workbench::run(const SetBackground& command) {
    display_.background = command.background;
    return succeeded();
}

Result Workbench::run(const ShowHeadsUp& command) {
    display_.heads_up = command.heads_up;
    return succeeded();
}

} // namespace kumiusd::workbench
