#pragma once

#include <inspection/observed.hpp>
#include <workbench/prim_rows.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace kumiusd::inspection {

// An image of the stage that a person got to see.
struct Frame {
    std::uint64_t id = 0;             // Counts the frames that the window has presented, from 1.
    workbench::Revision revision = 0; // Of the stage in it.
    double time = 0;                  // In the stage's time codes.
    std::uint64_t first = 0;          // The first frame that showed this revision.
    bool final = true; // Another one of the same view would look the same. False while the renderer improves it.
    unsigned width = 0, height = 0; // Of the image, in pixels.
};

// How images got from the renderer to the window. Counts are of all frames since the start, unless they say otherwise.
struct Presentation {
    // The renderer's own account of how it moved its images to Hydra. Of the current stage only.
    struct Transfers {
        std::string mode;     // Such as "gpu-copy".
        std::string fallback; // Why it did not take a better one, or "none".
        std::uint64_t gpu_copies = 0, gpu_copied_bytes = 0;
        std::uint64_t cpu_uploads = 0, cpu_downloads = 0, cpu_readbacks = 0;
    };
    // In milliseconds. CPU and GPU times overlap, so they do not add up.
    struct Timings {
        std::uint64_t frame = 0;       // The last one that the GPU is known to have completed.
        Observed<double> cpu_render;   // In the call that renders through Hydra.
        Observed<double> cpu_renderer; // The renderer's own wait in it.
        double cpu_fence_wait = 0;     // For the GPU to finish an earlier frame.
        double cpu_swapchain_wait = 0;
        double cpu_idle_wait = 0;      // For the whole device.
        Observed<double> gpu_span;     // From the start of the frame until the scene is ready for the UI.
        Observed<double> gpu_renderer; // The renderer's own work in it.
        Observed<double> gpu_copy;     // KumiUSD's copy in it.
        Observed<double> gpu_swapchain_wait;
        Observed<double> gpu_ui;
    };
    // On the GPU, in bytes, as the renderer reports it.
    struct Memory {
        std::size_t total = 0;
        std::optional<std::size_t> primvars, topology, shaders, textures; // Parts of it, if it tells them apart.
    };

    std::string renderer, hgi; // The plugin's ID, and the name of the graphics API.
    Observed<Transfers> transfers;
    std::uint64_t ui_copies = 0, ui_copied_bytes = 0; // KumiUSD's, on the GPU, from Hydra's image to the UI's.
    std::uint64_t frames = 0;                         // Presented.
    std::uint64_t swapchains = 0;                     // Created.
    std::uint64_t glyph_uploads = 0;                  // Of the UI's text.
    std::uint64_t readbacks = 0;                      // Of whole frames, which only a capture makes.
    Observed<Timings> timings;
    Observed<Memory> memory;
};

// The window with the stage, as far as it can be observed. The application supplies it. Answering must neither read an
// image back nor wait for the GPU.
class Host {
public:
    virtual ~Host() = default;
    // The last frame that showed the stage.
    virtual Observed<Frame> last_frame() const = 0;
    virtual Observed<Presentation> presentation() const = 0;
};

} // namespace kumiusd::inspection
