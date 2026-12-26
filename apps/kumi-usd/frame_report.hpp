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

// Names the path that the images take from the renderer to the UI, and any fallback.
std::string describe_path(const std::string& renderer, const std::optional<RendererTransfers>&);

// Collects the timings of frames, and describes them by their medians.
class FrameReport {
public:
    // `cpu_render` as Viewport::cpu_render().
    void add(const win32::Presenter::Timings&, double cpu_render);
    std::size_t frames() const { return cpu_render_.size(); }
    // Two lines: CPU, then GPU. A time that no frame measured is given as "not measured".
    std::array<std::string, 2> describe() const;
    void clear() { *this = {}; }

private:
    using Samples = std::vector<double>;
    Samples cpu_render_, cpu_fence_, cpu_swapchain_, cpu_idle_;
    Samples gpu_producer_, gpu_copy_, gpu_swapchain_, gpu_ui_;
};

} // namespace kumiusd
