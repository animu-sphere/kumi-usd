#include "../application.hpp"
#include <ui/dispatch.hpp>
#pragma warning(push, 0)
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <chrono>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace kumiusd {

using ui::take;

namespace {

// What the renderer needs to know of the workbench's settings.
hydra::DrawMode draw_mode(workbench::Shading shading) {
    using workbench::Shading;
    switch (shading) {
        case Shading::wireframe:
            return hydra::DrawMode::wireframe;
        case Shading::wireframe_on_surface:
            return hydra::DrawMode::wireframe_on_surface;
        case Shading::smooth:
            break;
        case Shading::flat:
            return hydra::DrawMode::flat;
        case Shading::points:
            return hydra::DrawMode::points;
        case Shading::geometry:
            return hydra::DrawMode::geometry;
        case Shading::geometry_smooth:
            return hydra::DrawMode::geometry_smooth;
        case Shading::geometry_flat:
            return hydra::DrawMode::geometry_flat;
    }
    return hydra::DrawMode::smooth;
}

hydra::Display display_of(const workbench::Workbench& workbench) {
    const auto& settings = workbench.display();
    return {.mode = draw_mode(settings.shading),
            .complexity = workbench::refinement(settings.complexity),
            .guides = settings.purposes.guide,
            .proxies = settings.purposes.proxy,
            .renders = settings.purposes.render,
            .scene_lights = settings.lights.scene,
            .camera_light = settings.lights.camera,
            .dome_light = settings.lights.dome,
            .dome_visible = settings.lights.dome_visible,
            .background = workbench::color(settings.background),
            .boxes = workbench.selection_boxes(),
            .output = settings.output};
}

} // namespace

hydra::View view_of(const workbench::Workbench& workbench) {
    const auto& prim = workbench.scene_camera();
    // Hydra does not know a camera in an instance by its path there.
    const bool known = !prim.IsEmpty() && !workbench.stage()->GetPrimAtPath(prim).IsInstanceProxy();
    return {workbench.camera(), known ? prim : pxr::SdfPath()};
}

bool Application::frame(win32::Capture* capture) {
    if (workbench.stage() != rendered) {
        rendered = workbench.stage();
        viewport.open(rendered);
    }
    follow_renderer();
    highlight_selection();
    const auto started = presenter.begin();
    if (!started) {
        last_played.reset();
        return false;
    }
    // The render time belongs to the same frame as the timings: the last one in this slot.
    auto& render = renders[started->slot];
    if (presenter.completed() && render) report.add(*presenter.completed(), *render);
    last_completed = std::exchange(render, std::nullopt);
    const auto scale = window.scale();
    const auto extent = presenter.extent();
    const kumihimo::Size logical{float(extent.width) / scale, float(extent.height) / scale};
    if (runtime->viewport() != logical) take(runtime->resize(logical));

    request = viewport_request(scale);
    figures.width = request.extent.width;
    figures.height = request.extent.height;
    show_heads_up();
    camera_frame->show(workbench, request.content.size); // With the image that it belongs to.
    if (request.visible) {
        const auto image =
            viewport.render(presenter, *started, {request.extent.width, request.extent.height},
                            pxr::UsdTimeCode(workbench.time()), view_of(workbench), display_of(workbench));
        take(runtime->bind_external_textures({{"viewport", image, request.extent}}));
        render = {viewport.cpu_render(), new_renderer_timings()};
    }
    presenter.end(runtime->frame(), logical, scale, capture);
    if (request.visible) {
        const auto id = presenter.counters().frames;
        render->frame = id;
        const bool same = shown_frame && shown_frame->revision == workbench.revision();
        shown_frame = {id,
                       workbench.revision(),
                       workbench.time(),
                       same ? shown_frame->first : id,
                       viewport.rests(),
                       request.extent.width,
                       request.extent.height};
    }
    // Only between two frames of one playback, which no dialog or opening of a stage came between.
    const auto now = std::chrono::steady_clock::now();
    if (workbench.animating() && last_played)
        report.add_interval(std::chrono::duration<double, std::milli>(now - *last_played).count());
    last_played = workbench.animating() ? std::optional(now) : std::nullopt;
    changed = request.visible && (!viewport.rests() || highlight_waits);
    return true;
}

kumihimo::ExternalTextureRequest Application::viewport_request(float scale) const {
    auto requests = take(runtime->external_texture_requests(scale));
    if (requests.size() != 1) throw std::logic_error("The workbench shows exactly one viewport");
    return std::move(requests.front());
}

std::optional<RendererTimings> Application::new_renderer_timings() {
    if (!reports_timings) return std::nullopt;
    auto timings = RendererTimings::read(viewport.statistics());
    reports_timings = timings.has_value();
    if (timings && std::exchange(renderer_frame, timings->frame) == timings->frame) timings.reset();
    return timings;
}

void Application::highlight_selection() {
    pxr::SdfPathVector paths;
    if (!workbench.animating()) paths = workbench.selection();
    std::erase(paths, pxr::SdfPath::AbsoluteRootPath());
    const auto view = view_of(workbench);
    const bool moved = std::exchange(highlighted_view, view) != view;
    highlight_waits = moved && !paths.empty() && renderer != hydra::storm();
    if (highlight_waits) paths.clear();
    // A change of the stage can replace a prim, whose highlight is lost then.
    const bool replaced = !paths.empty() && highlighted_revision != workbench.revision();
    if (paths == highlighted && !replaced) return;
    viewport.highlight(paths);
    highlighted = std::move(paths);
    highlighted_revision = workbench.revision();
}

std::optional<workbench::Hit> Application::pick(double x, double y) {
    if (workbench.stage() != rendered) return {}; // The frame is of another stage.
    auto hit = viewport.pick(x, y);
    if (!hit) return {};
    return workbench::Hit{std::move(hit->prim), std::move(hit->instancers)};
}

} // namespace kumiusd
