#include "frame_report.hpp"
#include <algorithm>
#include <cstdio>

namespace kumiusd {

namespace {

std::string median(std::vector<double> samples) {
    if (samples.empty()) return "not measured";
    const auto middle = samples.begin() + std::ptrdiff_t(samples.size() / 2);
    std::nth_element(samples.begin(), middle, samples.end());
    char text[32];
    std::snprintf(text, sizeof(text), "%.3f", *middle);
    return text;
}

} // namespace

std::optional<RendererTransfers> RendererTransfers::read(const pxr::VtDictionary& statistics) {
    const auto get = [&](const char* key, auto& value) {
        using Value = std::decay_t<decltype(value)>;
        const auto found = statistics.find(key);
        if (found == statistics.end() || !found->second.IsHolding<Value>()) return false;
        value = found->second.UncheckedGet<Value>();
        return true;
    };
    RendererTransfers result;
    if (get("hgi_transfer_mode", result.mode) && get("hgi_fallback_reason", result.fallback) &&
        get("hgi_gpu_copy_count", result.copies) && get("hgi_gpu_copy_bytes", result.copied_bytes) &&
        get("hgi_cpu_upload_count", result.cpu[0]) && get("hgi_cpu_download_count", result.cpu[1]) &&
        get("cpu_readback_aov_count", result.cpu[2]))
        return result;
    return std::nullopt;
}

std::string describe_path(const std::string& renderer, const std::optional<RendererTransfers>& transfers) {
    auto text = "Path: " + renderer + " (";
    if (!transfers) {
        text += "transfers not reported";
    } else {
        text += transfers->mode;
        if (transfers->fallback != "none") text += ", fallback: " + transfers->fallback;
        text += ", CPU transfers: " + std::to_string(transfers->cpu[0] + transfers->cpu[1] + transfers->cpu[2]);
    }
    return text + ") > GPU copy > UI";
}

void FrameReport::add(const win32::Presenter::Timings& timings, double cpu_render) {
    cpu_render_.push_back(cpu_render);
    cpu_fence_.push_back(timings.cpu_fence_wait);
    cpu_swapchain_.push_back(timings.cpu_swapchain_wait);
    cpu_idle_.push_back(timings.cpu_idle_wait);
    const auto add_measured = [](Samples& samples, const std::optional<double>& value) {
        if (value) samples.push_back(*value);
    };
    add_measured(gpu_producer_, timings.gpu_producer);
    add_measured(gpu_copy_, timings.gpu_copy);
    add_measured(gpu_swapchain_, timings.gpu_swapchain_wait);
    add_measured(gpu_ui_, timings.gpu_ui);
}

std::array<std::string, 2> FrameReport::describe() const {
    return {"CPU ms: Hydra " + median(cpu_render_) + "; waits: frame " + median(cpu_fence_) + ", swapchain " +
                median(cpu_swapchain_) + ", device idle " + median(cpu_idle_),
            "GPU ms: scene span " + median(gpu_producer_) + ", of which copy " + median(gpu_copy_) + "; UI " +
                median(gpu_ui_) + "; wait: swapchain " + median(gpu_swapchain_)};
}

} // namespace kumiusd
