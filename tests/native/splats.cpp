#include "native.hpp"
#include "expect.hpp"
#include "input.hpp"
#include "pixels.hpp"
#pragma warning(push, 0)
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <variant>

namespace kumiusd::native {

void check_splats(Options options) {
    options.camera = pxr::SdfPath("/Camera");
    Application app(options);
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    app.window.poll(false);
    expect_validation(app);
    using Linear = std::array<double, 3>;
    const Linear grey{background[0], background[1], background[2]}, wall{0.05, 0.4, 0.1};
    const Linear red{0.9, 0.2, 0.1}, blue{0.1, 0.2, 0.9};
    bool trained = true; // Merlin takes the colors of splats as sRGB, and decodes them after blending.
    // A splat over what lies behind it, at so many standard deviations from its center.
    const auto over = [&](const Linear& splat, const Linear& behind, double deviations, double opacity = 0.8) {
        const auto alpha = opacity * std::exp(-deviations * deviations / 2);
        const auto decoded = [&](double value) {
            if (!trained) return value;
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        Linear result;
        for (std::size_t i = 0; i < 3; ++i) result[i] = decoded(splat[i] * alpha) + behind[i] * (1 - alpha);
        return result;
    };
    const auto shows = [](const win32::Capture& image, double x, double y, const Linear& color, int tolerance) {
        const auto [width, height] = image.extent;
        const auto column = std::size_t(width / 2. + x * height / 2), row = std::size_t(height / 2. - y * height / 2);
        const auto* bytes = &image.pixels[(row * width + column) * 4];
        const Color actual{bytes[0], bytes[1], bytes[2]}, expected = encode_srgb(color[0], color[1], color[2]);
        if (close(actual, expected, tolerance)) return true;
        std::cerr << "At " << x << ", " << y << ":";
        for (std::size_t i = 0; i < 3; ++i) std::cerr << ' ' << int(actual[i]) << '/' << int(expected[i]);
        std::cerr << '\n';
        return false;
    };
    const auto shows_all = [&](const win32::Capture& image) {
        return shows(image, -0.5, 0, over(red, grey, 0), 3) && shows(image, -0.4, 0, over(red, grey, 1), 4) &&
               shows(image, -0.5, -0.1, over(red, grey, 1), 4) && shows(image, -0.5, 0.6, grey, 1) &&
               shows(image, 0.5, 0, over(blue, wall, 0), 3) && shows(image, 0.6, 0, over(blue, wall, 1), 4) &&
               shows(image, 0.5, -0.6, wall, 1);
    };
    const pxr::SdfPath splats("/Splats/Splat");
    const auto selects = [&](double x, double y, const pxr::SdfPathVector& paths) {
        const auto aspect = double(app.request.extent.width) / app.request.extent.height;
        click_scene(app, (1 + x / aspect) / 2, (1 - y) / 2);
        return app.workbench.selection() == paths;
    };

    expect(shows_all(still_image(app)), "splats are drawn over the background and a mesh, and hidden behind the mesh");
    check_merlin_transfers(app);
    expect(selects(0.5, -0.6, {pxr::SdfPath("/Wall")}), "a click selects the mesh before a splat");
    expect(selects(-0.5, 0, {splats}), "a click selects splats");
    // The scene index with which OpenUSD 26.08 marks what is selected does not know splats. Expect them mixed with yellow
    // here once it does.
    expect(shows_all(still_image(app)), "selected splats are not highlighted");
    expect(selects(-0.5, 0.6, {}), "a click beside the splats clears the selection");

    const auto turn = [&](const std::string& flag, bool on) {
        for (const auto& setting : app.workbench.renderer()->settings())
            if (setting.name == flag) require(app.workbench, workbench::SetRendererSettings{{{setting.key, on}}});
        expect(std::get<bool>(renderer_setting(app, flag).first) == on, "a setting for splats changes: " + flag);
    };
    const std::string on_gpu = "GPU Gaussian execution", srgb = "Gaussian sRGB radiance";
    expect(std::get<bool>(renderer_setting(app, srgb).first), "the colors of splats are taken as sRGB at first");
    const auto initial = std::get<bool>(renderer_setting(app, on_gpu).first);
    for (const bool gpu : {!initial, initial}) {
        turn(on_gpu, gpu);
        expect(shows_all(still_image(app)), "splats look the same when Merlin prepares them elsewhere");
        turn(srgb, trained = false);
        expect(shows_all(still_image(app)), "splats with linear colors are not decoded, and the mesh stays as it is");
        turn(srgb, trained = true);
    }
    expect_no_errors(app, "with splats");

    // Storm leaves them out without a word. What else the stage has is not compared, because of the known defect that
    // Storm sometimes shows nothing at all.
    require(app.workbench, workbench::UseRenderer{hydra::storm()});
    expect(shows(still_image(app), -0.5, 0, grey, 1) && selects(-0.5, 0, {}), "Storm does not draw splats");
    expect(app.message->read().empty(), "Storm does not tell that it leaves something out");
    expect_no_errors(app, "with splats and Storm");
    require(app.workbench, workbench::UseRenderer{options.renderer});

    // Each format opens as a stage of its own.
    const auto open = [&](const std::filesystem::path& path) {
        const auto name = path.u8string();
        app.requested.push_back(workbench::OpenStage{std::string(name.begin(), name.end())});
        app.execute_requested();
        app.settle();
    };
    for (const char* file : {"one-gaussian-ascii.ply", "compressed-sh1.ply", "decode-degree1-v2.spz", "decode-v4.spz",
                             "decode-degree1.sog", "decode-degree1-v3.sog", "decode-known.splat"}) {
        open(options.splats / file);
        const auto prim = app.workbench.stage()->GetPrimAtPath(pxr::SdfPath("/Asset/Splat"));
        expect(app.message->read().empty() && prim && prim.GetTypeName() == "ParticleField3DGaussianSplat",
               std::string("a splat file opens: ") + file + ' ' + app.message->read());
        const auto image = still_image(app);
        const auto empty = encode_srgb(grey[0], grey[1], grey[2]);
        std::size_t drawn = 0;
        for (std::size_t i = 0; i < image.pixels.size(); i += 4)
            drawn += !close(Color{image.pixels[i], image.pixels[i + 1], image.pixels[i + 2]}, empty, 5);
        std::cout << file << ": " << drawn << " pixels\n";
        expect(drawn > 0, std::string("a splat file is drawn: ") + file);
    }
    const auto stage = app.workbench.stage();
    open(options.splats / "mesh-not-gaussian.ply");
    expect(app.workbench.stage() == stage && app.message->read().find("GSPLY-E001") != std::string::npos,
           "a file without splats is refused with the plugin's reason");
    app.hgi.take_errors();

    // A file that changes on disk.
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-splats-\u3042-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto path = directory / "one.splat";
    const auto write = [&](const Color& color) {
        const std::array<float, 6> place{0, 0, 0, 1, 1, 1}; // Position and scale.
        const std::array<std::uint8_t, 8> rest{color[0], color[1], color[2], 204, 255, 128, 128, 128}; // And rotation.
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(place.data()), sizeof place);
        file.write(reinterpret_cast<const char*>(rest.data()), sizeof rest);
    };
    write({230, 51, 26});
    open(path);
    expect(app.message->read().empty() && shows(still_image(app), 0, 0, over({230 / 255., 0.2, 26 / 255.}, grey, 0), 3),
           "a splat is in the middle of the first view of its file");
    write({26, 51, 230});
    // OpenUSD compares modification times in whole seconds on Windows.
    std::filesystem::last_write_time(path, std::filesystem::last_write_time(path) + std::chrono::seconds(2));
    app.requested.push_back(workbench::ReloadLayers{});
    app.execute_requested();
    expect(app.message->read().empty() && shows(still_image(app), 0, 0, over({26 / 255., 0.2, 230 / 255.}, grey, 0), 3),
           "a splat file is read again");
    std::filesystem::remove_all(directory);
    expect_no_errors(app, "after opening splat files");
    std::cout << "Smoke test passed\n";
}

} // namespace kumiusd::native
