#include "native.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#include <iostream>
#include <string>
#include <variant>

namespace kumiusd::native {

void check_path_tracer(Options options) {
    options.camera = pxr::SdfPath("/Camera");
    Application app(options);
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    app.window.poll(false);
    expect_validation(app);
    // Lotus takes a sample for each pixel in every frame, and rests after 64.
    const auto converge = [&](const std::string& when) {
        app.settle();
        app.frame();
        int frames = 1;
        for (; frames < 100 && app.changed; ++frames) app.frame();
        expect(!app.changed, "a still view converges " + when);
        return frames;
    };
    const auto lights = [&](bool dome_visible) {
        auto lights = app.workbench.display().lights;
        lights.dome_visible = dome_visible;
        require(app.workbench, workbench::SetLights{lights});
    };

    expect(converge("at first") > 60, "Lotus takes all of its samples");
    const auto samples = [&](int count) {
        for (const auto& setting : app.workbench.renderer()->settings())
            if (setting.name == "Converged samples per pixel")
                require(app.workbench, workbench::SetRendererSettings{{{setting.key, count}}});
        expect(std::get<int>(renderer_setting(app, "Converged samples per pixel").first) == count,
               "the number of samples changes");
    };
    samples(16); // The rest needs no more, because the fixture's shapes only emit light.
    const auto with_dome = still_image(app);
    // A stage without lights gets an image of a beach around it, which is the background too.
    lights(false);
    converge("without the dome");
    expect(different(still_image(app), with_dome) > 0.2, "the dome's image is the background until it is hidden");
    check_frame(app, initial_size);

    // The image follows the time, and gathers samples again.
    require(app.workbench, workbench::SetTime{24});
    expect(converge("at another time") > 12, "a change starts the image again");
    check_frame(app, initial_size);
    require(app.workbench, workbench::SetPlaying{true});
    for (int i = 0; i < 60; ++i) {
        app.workbench.advance(1.0 / 60);
        app.window.poll(false);
        expect(app.frame(), "an animated frame presents");
    }
    check_frame(app, initial_size);
    require(app.workbench, workbench::SetPlaying{false});

    for (const VkExtent2D size : {VkExtent2D{801, 457}, {1500, 900}}) {
        resize(app, size);
        converge("after resizing");
        check_frame(app, size);
    }
    expect_no_errors(app, "with Lotus");

    // Lotus gives all prims the same ID, that of the background. Expect the ground here once it does better.
    click_scene(app, 0.5, 0.9);
    expect(app.workbench.selection().empty(), "a click selects nothing");

    require(app.workbench, workbench::UseRenderer{hydra::storm()});
    app.frame();
    require(app.workbench, workbench::UseRenderer{options.renderer});
    app.frame();
    samples(16);
    converge("after another renderer");
    check_frame(app, {1500, 900});
    expect_no_errors(app, "with Lotus after another renderer");
    std::cout << "Smoke test passed\n";
}

} // namespace kumiusd::native
