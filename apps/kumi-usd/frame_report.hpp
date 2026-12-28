#pragma once

#include <win32/presenter.hpp>
#include <pxr/base/vt/dictionary.h>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace kumiusd {

// How a renderer moved its images to Hydra, by its own account. Cumulative.
struct RendererTransfers {
    std::string mode, fallback;
    std::uint64_t copies = 0, copied_bytes = 0; // On the GPU.
    std::array<std::uint64_t, 3> cpu{};         // Uploads, downloads and readbacks.

    // Reads the statistics that Merlin reports. Empty for a renderer that does not report all of them.
    static std::optional<RendererTransfers> read(const pxr::VtDictionary& statistics);
};

// How long a renderer took for its last frame, by its own account, in milliseconds.
struct RendererTimings {
    std::uint64_t frame = 0;   // Changes with every frame it renders.
    double cpu_wait = 0;       // For its own rendering to complete.
    std::optional<double> gpu; // Without copies of its images to Hydra. Empty if not measured.

    // Reads the statistics that Merlin reports. Empty for a renderer that does not report them.
    static std::optional<RendererTimings> read(const pxr::VtDictionary& statistics);
};

// What a renderer uses, by its own account.
struct RendererUse {
    // On the GPU, in bytes, with parts of it by their Hydra names. Empty if not reported.
    std::optional<std::size_t> memory, primvars, topology, shaders, textures;
    std::optional<std::string> samples; // Completed by a progressive renderer.

    // Reads the statistics that OpenUSD names, which usdview shows too.
    static RendererUse read(const pxr::VtDictionary& statistics);
};

// Names the path that the images take from the renderer to the UI, and any fallback.
std::string describe_path(const std::string& renderer, const std::optional<RendererTransfers>&);

// Collects the timings of frames, and describes them by their medians.
class FrameReport {
public:
    // The rendering of a frame: `hydra` as Viewport::cpu_render(), and what the renderer reported.
    struct Render {
        double hydra = 0;
        std::optional<RendererTimings> renderer;
        std::uint64_t frame = 0; // The presenter's count of it, once it is presented.
    };
    void add(const win32::Presenter::Timings&, const Render&);
    // Adds the time from one frame to the next while the stage plays.
    void add_interval(double milliseconds) { intervals_.push_back(milliseconds); }
    std::size_t frames() const { return cpu_hydra_.size(); }
    // Two lines: CPU, then GPU. A time that no frame measured is given as "not measured".
    std::array<std::string, 2> describe() const;
    // Of the same medians, those that the heads-up display shows too. Empty if no frame measured them.
    std::optional<double> hydra() const;
    std::optional<double> gpu_producer() const;
    std::optional<double> gpu_renderer() const;
    // The mean, so that its inverse is the rate of the frames.
    std::optional<double> interval() const;
    void clear() { *this = {}; }

private:
    using Samples = std::vector<double>;
    Samples cpu_hydra_, cpu_renderer_, cpu_fence_, cpu_swapchain_, cpu_idle_;
    Samples gpu_producer_, gpu_renderer_, gpu_copy_, gpu_swapchain_, gpu_ui_;
    Samples intervals_;
};

} // namespace kumiusd
