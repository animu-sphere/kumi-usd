#pragma once

#include <application.hpp>

namespace kumiusd::native {

// The parts of the smoke test, by the files that have them. Each leaves the window as the next one expects it.

// window.cpp
void check_heads_up(Application& app, bool merlin);
void check_menus(Application& app);
void check_hydra_scene(Application& app);
void check_viewer_mode(Application& app);

// panels.cpp
void check_prims(Application& app);
void check_properties(Application& app);
void check_playing(Application& app);
void check_timeline(Application& app);

// camera.cpp
void check_camera(Application& app);
void check_free_camera(Options options);

// picking.cpp
void check_picking(Application& app);
void check_picking_instances(Application& app, const Options& options);

// display.cpp
void check_display(Application& app, const Options& options);

// stage.cpp
void check_stage_change(Application& app);
void check_opening(Application& app, const Options& options);
void check_loading(Application& app, const Options& options);
void check_variants(Application& app, const Options& options);
void check_workflow(Application& app, const Options& options);

// observations.cpp
void check_report(Application& app, bool merlin);
void check_observations(Application& app, bool merlin);

// renderer.cpp
void check_renderer(Application& app, const Options& options);
void check_switching(Application& app);

// agent.cpp
void check_trace(Options options);

} // namespace kumiusd::native
