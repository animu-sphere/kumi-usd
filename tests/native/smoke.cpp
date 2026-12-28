#include "native.hpp"
#include "checks.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <cstdint>
#include <iostream>
#include <optional>

namespace kumiusd::native {

void smoke(Options options) {
    options.camera = pxr::SdfPath("/Camera");
    std::uint64_t frames = 0;
    {
        Application app(options);
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(app.device.physical_device, &properties);
        std::cout << "Device: " << properties.deviceName << ", from HgiVulkan\nRenderer: " << options.renderer << '\n';
        expect_no_errors(app, "during startup");
        expect_validation(app);
        expect(app.workbench.display().heads_up.shown, "the heads-up display is shown at first");
        require(app.workbench, without_heads_up);
        app.settle();

        app.window.poll(false);
        check_frame(app, initial_size);
        // Overlapping frames, with the object moving, and no readback.
        const bool merlin = options.renderer == "HdMerlinRendererPlugin";
        std::optional<RendererTransfers> transfers;
        if (merlin) transfers = merlin_transfers(app);
        const auto before = app.presenter.counters();
        for (int i = 0; i < 60; ++i) {
            app.workbench.advance(1.0 / 60);
            app.window.poll(false);
            expect(app.frame(), "an animated frame presents");
        }
        const auto after = app.presenter.counters();
        expect(after.frames == before.frames + 60 && after.capture_readbacks == before.capture_readbacks,
               "ordinary frames read nothing back");
        expect(after.glyph_uploads <= before.glyph_uploads + win32::Presenter::frames_in_flight,
               "unchanged text uploads no glyphs");
        if (merlin) check_merlin_copies(app, *transfers, 60);
        check_report(app, merlin);
        check_heads_up(app, merlin);
        check_observations(app, merlin);
        check_playing(app);
        check_timeline(app);
        check_menus(app);
        check_hydra_scene(app);
        check_viewer_mode(app);
        check_prims(app);
        check_properties(app);
        check_camera(app);
        check_stage_change(app);
        check_picking(app);
        check_picking_instances(app, options);
        check_display(app, options);
        expect_no_errors(app, "with other display settings");
        check_renderer(app, options);
        check_opening(app, options);
        check_switching(app);
        check_loading(app, options);
        check_variants(app, options);
        check_workflow(app, options);
        check_frame(app, initial_size);
        expect_no_errors(app, "in steady frames");
        // A still scene converges, so that an idle window can sleep.
        for (int i = 0; i < 30 && app.changed; ++i) app.frame();
        expect(!app.changed, "a still scene converges");

        for (const VkExtent2D size : {VkExtent2D{800, 600}, {801, 457}, {1500, 900}}) {
            resize(app, size);
            check_frame(app, size);
            for (int i = 0; i < 3; ++i) app.frame();
        }
        expect_no_errors(app, "while resizing");

        ShowWindow(app.window.handle(), SW_MINIMIZE);
        app.window.poll(false);
        expect(!app.frame(), "a minimized window presents nothing");
        ShowWindow(app.window.handle(), SW_RESTORE);
        app.window.poll(false);
        check_frame(app, {1500, 900});
        expect_no_errors(app, "after minimizing");
        if (merlin) check_merlin_transfers(app); // Resizing caused no fallback either.
        // Frames are still in flight when the application shuts down.
        app.frame();
        choose(app, "menus-file", "quit");
        expect(app.window.closed(), "a menu quits");
        frames = app.presenter.counters().frames;
    }
    check_free_camera(options);
    check_trace(options);
    std::cout << "Smoke test passed: " << frames << " frames, no unexpected validation errors\n";
}

} // namespace kumiusd::native
