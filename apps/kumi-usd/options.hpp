#pragma once

#include <hydra/scene_renderer.hpp>
#include <pxr/base/tf/token.h>
#include <pxr/usd/sdf/path.h>
#include <filesystem>
#include <string>
#include <vector>

namespace kumiusd {

// What the command line asks for.
struct Options {
    std::string stage;
    pxr::SdfPath camera;     // Empty for a free camera that frames the stage.
    bool payloads = true;    // Whether to load them, also for stages that the File menu opens.
    pxr::SdfPathVector mask; // The only prims to include. Empty for all.
    pxr::TfToken renderer = hydra::storm();
    bool renderer_given = false; // Rather than that default.
    bool smoke = false;
    std::filesystem::path splats; // For the smoke test: a directory with splat files of each format.
    // A benchmark run writes its raw samples to this file and its last image beside it, as .ppm.
    std::filesystem::path benchmark;
    std::filesystem::path interaction_benchmark; // Also writes raw samples, of operating the panels.
    std::string agents;                   // The name at which agents can connect from the start. Empty for no agents.
    std::filesystem::path trace;          // Where to record the commands.
    std::filesystem::path repeat;         // Such a record, to repeat before anything else.
    std::filesystem::path pick_benchmark; // And of picking and highlighting in the view.
    std::filesystem::path scene_test;     // Where the scene test writes what it saw.
    pxr::SdfPath subject;                 // The prim that it works with,
    std::string variant_set, variant;     // and the variant that it selects there.
    int viewport_width = 1280, viewport_height = 720, frames = 300;
    bool vsync = true;
};

// Asks for the stage if the arguments name none. Then the result has none if the user cancelled.
Options parse(const std::vector<std::string>& arguments);

} // namespace kumiusd
