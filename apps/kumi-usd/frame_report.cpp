#include "frame_report.hpp"
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/imaging/hd/tokens.h>
#pragma warning(pop)
#include <algorithm>
#include <cstdio>
#include <numeric>

namespace kumiusd {

namespace {

std::optional<double> middle_of(std::vector<double> samples) {
    if (samples.empty()) return std::nullopt;
    const auto middle = samples.begin() + std::ptrdiff_t(samples.size() / 2);
    std::nth_element(samples.begin(), middle, samples.end());
    return *middle;
}

std::string median(const std::vector<double>& samples) {
    const auto middle = middle_of(samples);
    if (!middle) return "not measured";
    char text[32];
    std::snprintf(text, sizeof(text), "%.3f", *middle);
    return text;
}

// Reads one statistic. False if it is missing or has another type.
template<class Value> bool get(const pxr::VtDictionary& statistics, const char* key, Value& value) {
    const auto found = statistics.find(key);
    if (found == statistics.end() || !found->second.IsHolding<Value>()) return false;
    value = found->second.UncheckedGet<Value>();
    return true;
}

} // namespace

std::optional<RendererTransfers> RendererTransfers::read(const pxr::VtDictionary& statistics) {
    RendererTransfers result;
    if (get(statistics, "hgi_transfer_mode", result.mode) && get(statistics, "hgi_fallback_reason", result.fallback) &&
        get(statistics, "hgi_gpu_copy_count", result.copies) &&
        get(statistics, "hgi_gpu_copy_bytes", result.copied_bytes) &&
        get(statistics, "hgi_cpu_upload_count", result.cpu[0]) &&
        get(statistics, "hgi_cpu_download_count", result.cpu[1]) &&
        get(statistics, "cpu_readback_aov_count", result.cpu[2]))
        return result;
    return std::nullopt;
}

std::optional<RendererTimings> RendererTimings::read(const pxr::VtDictionary& statistics) {
    RendererTimings result;
    std::uint64_t wait = 0, gpu = 0; // In nanoseconds.
    if (!get(statistics, "timing_frame", result.frame) || !get(statistics, "completion_wait_ns", wait))
        return std::nullopt;
    result.cpu_wait = double(wait) / 1e6;
    if (get(statistics, "gpu_execution_ns", gpu)) result.gpu = double(gpu) / 1e6;
    return result;
}

RendererUse RendererUse::read(const pxr::VtDictionary& statistics) {
    RendererUse result;
    const auto bytes = [&](const pxr::TfToken& name, std::optional<std::size_t>& value) {
        std::size_t found = 0;
        if (get(statistics, name.GetText(), found)) value = found;
    };
    bytes(pxr::HdPerfTokens->gpuMemoryUsed, result.memory);
    bytes(pxr::HdPerfTokens->textureMemory, result.textures);
    bytes(pxr::HdTokens->primvar, result.primvars);
    bytes(pxr::HdTokens->topology, result.topology);
    bytes(pxr::HdTokens->drawingShader, result.shaders);
    // Renderers count them in different types.
    const auto samples = statistics.find(pxr::HdPerfTokens->numCompletedSamples.GetString());
    if (samples != statistics.end()) result.samples = pxr::TfStringify(samples->second);
    return result;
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

void FrameReport::add(const win32::Presenter::Timings& timings, const Render& render) {
    cpu_hydra_.push_back(render.hydra);
    cpu_fence_.push_back(timings.cpu_fence_wait);
    cpu_swapchain_.push_back(timings.cpu_swapchain_wait);
    cpu_idle_.push_back(timings.cpu_idle_wait);
    const auto add_measured = [](Samples& samples, const std::optional<double>& value) {
        if (value) samples.push_back(*value);
    };
    if (render.renderer) {
        cpu_renderer_.push_back(render.renderer->cpu_wait);
        add_measured(gpu_renderer_, render.renderer->gpu);
    }
    add_measured(gpu_producer_, timings.gpu_producer);
    add_measured(gpu_copy_, timings.gpu_copy);
    add_measured(gpu_swapchain_, timings.gpu_swapchain_wait);
    add_measured(gpu_ui_, timings.gpu_ui);
}

std::optional<double> FrameReport::hydra() const { return middle_of(cpu_hydra_); }
std::optional<double> FrameReport::gpu_producer() const { return middle_of(gpu_producer_); }
std::optional<double> FrameReport::gpu_renderer() const { return middle_of(gpu_renderer_); }

std::optional<double> FrameReport::interval() const {
    if (intervals_.empty()) return std::nullopt;
    return std::accumulate(intervals_.begin(), intervals_.end(), 0.) / double(intervals_.size());
}

std::array<std::string, 2> FrameReport::describe() const {
    return {"CPU ms: Hydra " + median(cpu_hydra_) + ", of which renderer's wait " + median(cpu_renderer_) +
                "; waits: frame " + median(cpu_fence_) + ", swapchain " + median(cpu_swapchain_) + ", device idle " +
                median(cpu_idle_),
            "GPU ms: scene span " + median(gpu_producer_) + ", of which renderer " + median(gpu_renderer_) + ", copy " +
                median(gpu_copy_) + "; UI " + median(gpu_ui_) + "; wait: swapchain " + median(gpu_swapchain_)};
}

} // namespace kumiusd
