#include "checks.hpp"
#include "expect.hpp"
#pragma warning(push, 0)
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <cstdint>
#include <iostream>
#include <optional>
#include <set>
#include <string>

namespace kumiusd::native {

// Reports 60 ordinary frames, and checks that their times were measured and are consistent. Merlin gives its own too.
void check_report(Application& app, bool merlin) {
    app.report.clear();
    const auto before = app.presenter.counters();
    const auto copies = app.viewport.copies();
    // The first frame that completes below was drawn before the last ones, which are still in flight.
    auto merlin_frame = app.renderer_frame - win32::Presenter::frames_in_flight;
    for (int i = 0; i < 60; ++i) {
        app.workbench.advance(1.0 / 60);
        app.window.poll(false);
        expect(app.frame(), "a measured frame presents");
        const auto& timings = app.presenter.completed();
        expect(timings && timings->gpu_producer && timings->gpu_copy && timings->gpu_swapchain_wait && timings->gpu_ui,
               "every completed frame has its GPU times");
        expect(*timings->gpu_copy > 0 && *timings->gpu_copy <= *timings->gpu_producer && *timings->gpu_ui > 0,
               "the copy is part of the producer's GPU time");
        const auto& render = app.last_completed;
        expect(render && render->renderer.has_value() == merlin, "Merlin, and only Merlin, reports its own times");
        if (merlin) {
            const auto& own = *render->renderer;
            expect(own.frame == ++merlin_frame, "Merlin's times belong to the frame that completed");
            expect(own.cpu_wait <= render->hydra, "Merlin waits inside the call that renders");
            expect(own.gpu && *own.gpu > 0 && *own.gpu + *timings->gpu_copy <= *timings->gpu_producer,
                   "Merlin's GPU time and the copy are parts of the producer's");
        }
        expect(timings->cpu_idle_wait == 0, "ordinary frames do not wait for the device to become idle");
    }
    const auto& extent = app.request.extent;
    const auto count = app.viewport.copies().count - copies.count;
    expect(count == 60 && app.viewport.copies().bytes - copies.bytes == count * extent.width * extent.height * 4,
           "KumiUSD copies color once in every frame");
    expect(app.presenter.counters().swapchains == before.swapchains, "ordinary frames keep the swapchain");
    expect(app.report.frames() == 60, "the report covers every frame");
    app.show_report();
    for (const auto& line : *app.status) std::cout << line.read() << '\n';
    expect(app.report.frames() == 0, "a report starts anew");
}

// Observing everything in every frame costs the frames nothing, and tells which frame first showed a change.
void check_observations(Application& app, bool merlin) {
    using Why = inspection::Unavailable::Why;
    const auto& observer = app.observer;
    const pxr::SdfPath object("/World/Object"), points("/World/Object.points");
    std::uint64_t last = 0;
    std::set<std::string> matrices;
    const auto observe = [&] {
        const auto session = observer.session();
        const auto presentation = observer.presentation();
        expect(session && session->state.frame && session->view && session->renderer && observer.stage() &&
                   observer.prims() && observer.properties(object) && observer.value(points) &&
                   observer.metadata(object) && observer.layers(object) && observer.composition(object) &&
                   observer.diagnostics() && observer.hydra_scenes() && observer.hydra_prims() &&
                   observer.hydra_sources({.prim = object}) && observer.debug_flags(),
               "everything can be observed between two frames");
        const auto& frame = *session->state.frame;
        expect(frame.id == app.presenter.counters().frames && frame.revision == app.workbench.revision() &&
                   frame.first <= frame.id && frame.width == app.request.extent.width &&
                   frame.height == app.request.extent.height,
               "an observation names the last frame");
        expect(presentation && presentation->frames == frame.id && presentation->renderer == app.renderer &&
                   presentation->transfers.operator bool() == merlin,
               "the presentation is observed, with the transfers that Merlin reports");
        if (!merlin)
            expect(presentation->transfers.unavailable().why == Why::unsupported, "what Storm does not report is said");
        expect(presentation->timings.operator bool(), "the last completed frame has its times");
        const auto& times = *presentation->timings;
        expect(times.frame + win32::Presenter::frames_in_flight == frame.id && times.frame > last,
               "the times name the frame that completed");
        expect(times.cpu_render && times.gpu_span && times.gpu_copy && times.gpu_ui && times.cpu_idle_wait == 0 &&
                   times.gpu_renderer.operator bool() == merlin && times.cpu_renderer.operator bool() == merlin,
               "the times are those that were measured, and no frame waits for the device to become idle");
        last = times.frame;
        // What Hydra passed on for this frame, and not for another one.
        const auto matrix = observer.hydra_value({.prim = object, .source = {"xform", "matrix"}});
        expect(matrix && matrix->type == "GfMatrix4d" && matrix->rows.size() == 4 &&
                   matrix->state.frame->id == frame.id,
               "a value in Hydra can be observed");
        matrices.insert(matrix->rows[3].value);
    };
    const auto step = [&] {
        app.workbench.advance(1.0 / 60);
        app.window.poll(false);
        expect(app.frame(), "an observed frame presents");
    };
    for (std::uint32_t i = 0; i < win32::Presenter::frames_in_flight; ++i) step();
    std::optional<RendererTransfers> transfers;
    if (merlin) transfers = merlin_transfers(app);
    const auto before = app.presenter.counters();
    const auto copies = app.viewport.copies().count;
    for (int i = 0; i < 60; ++i) {
        step();
        observe();
    }
    const auto after = app.presenter.counters();
    expect(after.frames == before.frames + 60 && after.capture_readbacks == before.capture_readbacks &&
               after.swapchains == before.swapchains && app.viewport.copies().count == copies + 60,
           "observing adds no frame, no copy and no readback");
    if (merlin) check_merlin_copies(app, *transfers, 60);
    expect(matrices.size() > 30, "a value in Hydra follows the time");
    const auto nowhere = observer.hydra_sources({.prim = pxr::SdfPath("/Nowhere")});
    expect(!nowhere && nowhere.unavailable().why == Why::missing, "Hydra has nothing at a path without a prim");
    // Every scene index of the chain can be asked, also those that the panel does not show at first.
    const auto scenes = observer.hydra_scenes();
    std::cout << "Hydra's scene indices: " << scenes->total << '\n';
    for (const auto& entry : scenes->rows)
        expect(observer.hydra_prims({.index = entry.key}) &&
                   observer.hydra_sources({.index = entry.key}).operator bool(),
               "every scene index can be observed");

    const auto stage = app.workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    const auto ground = stage->GetPrimAtPath(pxr::SdfPath("/World/Ground"));
    const auto shown = app.presenter.counters().frames;
    ground.SetActive(false);
    const auto unsettled = observer.stage();
    expect(!unsettled && unsettled.unavailable().why == Why::outdated, "an unsettled change is not mixed in");
    expect(!observer.hydra_prims(), "Hydra is not asked about a stage that it has not seen");
    app.settle();
    expect(!observer.hydra_prims(), "Hydra is not asked before a frame has passed the change on");
    const auto settled = observer.stage();
    expect(settled && settled->state.frame->id == shown && settled->state.frame->revision < settled->state.revision,
           "an observation tells that a change is not on the screen yet");
    for (int i = 0; i < 3; ++i) expect(app.frame(), "a changed stage presents");
    const auto later = observer.stage();
    expect(observer.hydra_prims().operator bool(), "Hydra can be asked again after a frame");
    expect(later && later->state.frame->id == shown + 3 && later->state.frame->first == shown + 1 &&
               later->state.frame->revision == later->state.revision,
           "an observation names the frame that first showed a change");
    ground.SetActive(true);
    app.settle();

    // What went wrong is kept with the command that it belongs to.
    const auto told = app.log.last();
    app.requested.push_back(workbench::SelectPrims{{pxr::SdfPath("/Nowhere")}});
    app.execute_requested();
    const auto messages = observer.diagnostics(told);
    expect(messages && messages->rows.size() == 1 && messages->rows[0].command == "selection.set" &&
               messages->rows[0].source == Origin::command && messages->rows[0].frame == shown + 3 &&
               messages->rows[0].revision == app.workbench.revision(),
           "a refusal can be observed");
}

} // namespace kumiusd::native
