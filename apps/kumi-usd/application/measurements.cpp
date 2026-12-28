#include "../application.hpp"
#include <ui/dispatch.hpp>
#include <algorithm>
#include <optional>

namespace kumiusd {

namespace authoring = kumihimo::authoring;
using ui::take;

void Application::show_report() {
    const auto times = report.describe();
    const auto statistics = viewport.statistics();
    const auto path = describe_path(renderer, RendererTransfers::read(statistics));
    reports_timings = RendererTimings::read(statistics).has_value();
    figures.render = report.hydra();
    figures.interval = report.interval();
    figures.gpu_span = report.gpu_producer();
    figures.gpu_renderer = report.gpu_renderer();
    const auto use = renderer_use(statistics);
    figures.memory.reset();
    if (use.memory) figures.memory = {*use.memory, use.primvars, use.topology, use.shaders, use.textures};
    figures.samples = use.samples;
    show_heads_up();
    take(runtime->update([&](authoring::Change& change) {
        change.set((*status)[0], path);
        change.set((*status)[1], times[0]);
        change.set((*status)[2], times[1]);
    }));
    report.clear();
}

RendererUse Application::renderer_use(const pxr::VtDictionary& statistics) const {
    auto use = RendererUse::read(statistics);
    // OpenUSD 26.08 adds Storm's textures to its total twice: HdStResourceRegistry::_TallyResourceAllocation() does,
    // and then HdStRenderDelegate::GetRenderStats().
    if (renderer == hydra::storm() && use.memory && use.textures) *use.memory -= std::min(*use.memory, *use.textures);
    return use;
}

inspection::Observed<inspection::Frame> Application::last_frame() const {
    if (shown_frame) return *shown_frame;
    return inspection::Unavailable{Why::unmeasured, "No frame has shown the stage yet"};
}

inspection::Observed<inspection::Presentation> Application::presentation() const {
    const auto statistics = viewport.statistics();
    const auto& counters = presenter.counters();
    return inspection::Presentation{.renderer = renderer,
                                    .hgi = figures.hgi,
                                    .transfers = observe_transfers(statistics),
                                    .ui_copies = viewport.copies().count,
                                    .ui_copied_bytes = viewport.copies().bytes,
                                    .frames = counters.frames,
                                    .swapchains = counters.swapchains,
                                    .glyph_uploads = counters.glyph_uploads,
                                    .readbacks = counters.capture_readbacks,
                                    .timings = observe_timings(),
                                    .memory = observe_memory(statistics)};
}

inspection::Observed<inspection::Presentation::Transfers>
Application::observe_transfers(const pxr::VtDictionary& statistics) {
    const auto from = RendererTransfers::read(statistics);
    if (!from) return inspection::Unavailable{Why::unsupported, "The renderer does not report its transfers"};
    return inspection::Presentation::Transfers{from->mode,   from->fallback, from->copies, from->copied_bytes,
                                               from->cpu[0], from->cpu[1],   from->cpu[2]};
}

inspection::Observed<inspection::Presentation::Memory>
Application::observe_memory(const pxr::VtDictionary& statistics) const {
    const auto use = renderer_use(statistics);
    if (!use.memory) return inspection::Unavailable{Why::unsupported, "The renderer does not report its memory"};
    return inspection::Presentation::Memory{*use.memory, use.primvars, use.topology, use.shaders, use.textures};
}

inspection::Observed<inspection::Presentation::Timings> Application::observe_timings() const {
    const auto& completed = presenter.completed();
    if (!completed) return inspection::Unavailable{Why::unmeasured, "No frame is known to be completed yet"};
    const auto measured = [](const std::optional<double>& time, const char* otherwise) -> inspection::Observed<double> {
        if (time) return *time;
        return inspection::Unavailable{Why::unmeasured, otherwise};
    };
    constexpr auto no_gpu_time = "The GPU time of this frame was not measured";
    constexpr auto no_scene = "This frame did not show the stage, or did with a former renderer";
    constexpr auto no_renderer_time = "The renderer reported no time for this frame";
    const bool rendered_scene = last_completed && last_completed->frame == completed->frame;
    const auto own = rendered_scene ? last_completed->renderer : std::nullopt;
    return inspection::Presentation::Timings{
        .frame = completed->frame,
        .cpu_render = measured(rendered_scene ? std::optional(last_completed->hydra) : std::nullopt, no_scene),
        .cpu_renderer = measured(own ? std::optional(own->cpu_wait) : std::nullopt, no_renderer_time),
        .cpu_fence_wait = completed->cpu_fence_wait,
        .cpu_swapchain_wait = completed->cpu_swapchain_wait,
        .cpu_idle_wait = completed->cpu_idle_wait,
        .gpu_span = measured(completed->gpu_producer, no_gpu_time),
        .gpu_renderer = measured(own ? own->gpu : std::nullopt, no_renderer_time),
        .gpu_copy = measured(completed->gpu_copy, no_gpu_time),
        .gpu_swapchain_wait = measured(completed->gpu_swapchain_wait, no_gpu_time),
        .gpu_ui = measured(completed->gpu_ui, no_gpu_time)};
}

} // namespace kumiusd
