#pragma once

#include <workbench/workbench.hpp>
#include <cstddef>
#include <optional>
#include <string>

namespace kumiusd::ui {

// What the application knows of the images in the view. Times are in milliseconds. Empty where nothing was measured, or
// where the renderer reports nothing.
struct RenderFigures {
    std::string renderer, hgi; // Their names for people.
    unsigned width = 0, height = 0;
    std::optional<double> render;       // CPU time of the call that renders through Hydra.
    std::optional<double> interval;     // From one frame to the next while the stage plays.
    std::optional<double> gpu_span;     // From the start of a frame until the GPU is done with the scene.
    std::optional<double> gpu_renderer; // The renderer's own work in it, as it reports.
    // On the GPU, in bytes, as the renderer reports it.
    struct Memory {
        std::size_t total = 0;
        std::optional<std::size_t> primvars, topology, shaders, textures; // Parts of it.
    };
    std::optional<Memory> memory;
    std::optional<std::string> samples; // That a progressive renderer has completed.
};

// The heads-up display over the view, by its places there. Each has lines, or is empty to show nothing.
struct HeadsUpText {
    std::string renderer; // Top right.
    std::string view;     // Bottom right: the camera and the complexity.
    std::string figures;  // Bottom left: performance and the GPU.
    std::string subtree;  // Top left.
    bool operator==(const HeadsUpText&) const = default;
};

// What to show with the workbench's settings. Counts the subtrees only if they are shown. Needs a stage. Call the
// workbench's settle() first.
HeadsUpText heads_up(const workbench::Workbench&, const RenderFigures&);

} // namespace kumiusd::ui
