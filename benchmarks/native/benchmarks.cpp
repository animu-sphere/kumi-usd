#include "benchmarks.hpp"
#include "../../tests/native/input.hpp"
#include "../../tests/native/pixels.hpp"
#include <application.hpp>
#include <ui/dispatch.hpp>
#pragma warning(push, 0)
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace kumiusd::benchmarks {

namespace authoring = kumihimo::authoring;
using native::center;
using native::resize;
using native::without_heads_up;
using ui::take;

namespace {

// Gives the viewport the requested size in pixels.
void fit_viewport(Application& app, const Options& options) {
    // The bars and the lower panes take the rest, so find the window's size from the viewport's.
    VkExtent2D window{std::uint32_t(options.viewport_width), std::uint32_t(options.viewport_height)};
    const auto matches = [&] {
        return int(app.request.extent.width) == options.viewport_width &&
               int(app.request.extent.height) == options.viewport_height;
    };
    for (int i = 0; i < 4 && !matches(); ++i) {
        resize(app, window);
        if (!app.frame()) throw std::runtime_error("The window is not visible");
        const auto higher = options.viewport_height - int(app.request.extent.height);
        window.width += options.viewport_width - int(app.request.extent.width);
        window.height += higher;
        const auto top = app.top_height->read() + higher / app.window.scale();
        take(app.runtime->update([&](authoring::Change& change) { change.set(*app.top_height, top); }));
    }
    if (!matches()) throw std::runtime_error("The viewport cannot get the requested size on this desktop");
}

} // namespace

void benchmark(const Options& options) {
    constexpr int warmup = 60;
    Application app(options);
    require(app.workbench, without_heads_up); // As in usdview. The last image shows the scene alone.
    fit_viewport(app, options);

    std::ofstream file(options.benchmark);
    file << std::setprecision(6);
    const auto write = [&](const char* name, const std::vector<double>& samples) {
        file << ",\n\"" << name << "\": [";
        for (std::size_t i = 0; i < samples.size(); ++i) file << (i ? "," : "") << samples[i];
        file << "]";
    };
    std::vector<double> interval, hydra, fence, swapchain, idle, span, copy, ui;
    const auto start = app.workbench.stage()->GetStartTimeCode();
    const int codes = std::max(1, int(app.workbench.stage()->GetEndTimeCode() - start));
    std::optional<RendererTransfers> before;
    auto last = std::chrono::steady_clock::now();
    for (int i = 0; i < warmup + options.frames; ++i) {
        if (i == warmup) before = RendererTransfers::read(app.viewport.statistics());
        require(app.workbench, workbench::SetTime{start + i % codes});
        app.window.poll(false);
        if (!app.frame()) throw std::runtime_error("The window is not visible");
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
        if (i < warmup) continue;
        interval.push_back(elapsed);
        hydra.push_back(app.viewport.cpu_render());
        if (const auto& timings = app.presenter.completed()) {
            fence.push_back(timings->cpu_fence_wait);
            swapchain.push_back(timings->cpu_swapchain_wait);
            idle.push_back(timings->cpu_idle_wait);
            if (timings->gpu_producer) span.push_back(*timings->gpu_producer);
            if (timings->gpu_copy) copy.push_back(*timings->gpu_copy);
            if (timings->gpu_ui) ui.push_back(*timings->gpu_ui);
        }
    }
    const auto after = RendererTransfers::read(app.viewport.statistics());
    file << "{\n\"host\": \"KumiUSD\",\n\"viewport\": [" << app.request.extent.width << "," << app.request.extent.height
         << "],\n\"vsync\": " << (options.vsync ? "true" : "false") << ",\n\"warmup\": " << warmup;
    if (before && after)
        file << ",\n\"mode\": \"" << after->mode << "\",\n\"gpu_copies\": " << after->copies - before->copies
             << ",\n\"gpu_copy_bytes\": " << after->copied_bytes - before->copied_bytes
             << ",\n\"cpu_uploads\": " << after->cpu[0] - before->cpu[0]
             << ",\n\"cpu_downloads\": " << after->cpu[1] - before->cpu[1]
             << ",\n\"cpu_readbacks\": " << after->cpu[2] - before->cpu[2];
    write("frame_ms", interval);
    write("render_call_ms", hydra);
    write("cpu_fence_wait_ms", fence);
    write("cpu_swapchain_wait_ms", swapchain);
    write("cpu_idle_wait_ms", idle);
    write("gpu_scene_span_ms", span);
    write("gpu_copy_ms", copy);
    write("gpu_ui_ms", ui);
    file << "\n}\n";

    // The image at the first time code, for a comparison with the other host's.
    require(app.workbench, workbench::SetTime{start});
    for (int i = 0; i < 30; ++i) app.frame();
    win32::Capture capture;
    app.frame(&capture);
    auto image = options.benchmark;
    std::ofstream pixels(image.replace_extension(".ppm"), std::ios::binary);
    pixels << "P6\n" << options.viewport_width << " " << options.viewport_height << "\n255\n";
    const auto left = std::size_t(std::lround(app.request.content.origin.x * app.window.scale()));
    const auto top = std::size_t(std::lround(app.request.content.origin.y * app.window.scale()));
    for (int y = 0; y < options.viewport_height; ++y)
        for (int x = 0; x < options.viewport_width; ++x)
            pixels.write(
                reinterpret_cast<const char*>(&capture.pixels[((top + y) * capture.extent.width + left + x) * 4]), 3);
    app.report_errors();
    if (!file || !pixels) throw std::runtime_error("Cannot write the benchmark's results");
}

void interaction_benchmark(const Options& options) {
    Application app(options);
    const auto window = app.window.handle();
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    app.window.poll(false);

    std::ofstream file(options.interaction_benchmark);
    file << std::setprecision(6) << "{";
    const char* separator = "\n";
    const auto correct = [](bool condition, const std::string& step) {
        if (!condition) throw std::runtime_error("The step \"" + step + "\" did not do what it measures");
    };
    // `act` gives input to the window. `prepare` is not measured, and nor are the first samples.
    using Step = std::function<void()>;
    const auto measure = [&](const std::string& name, int count, const Step& prepare, const Step& act,
                             const std::function<bool()>& done) {
        constexpr int warmup = 2;
        std::array<std::vector<double>, 2> samples;
        for (int i = 0; i < warmup + count; ++i) {
            prepare();
            app.dispatch_input();
            app.settle();
            for (std::uint32_t j = 0; j <= win32::Presenter::frames_in_flight; ++j) app.frame();
            const auto start = std::chrono::steady_clock::now();
            act();
            app.dispatch_input();
            app.settle();
            const auto settled = std::chrono::steady_clock::now();
            const bool presented = app.frame();
            const auto end = std::chrono::steady_clock::now();
            correct(presented && done(), name);
            if (i < warmup) continue;
            samples[0].push_back(std::chrono::duration<double, std::milli>(settled - start).count());
            samples[1].push_back(std::chrono::duration<double, std::milli>(end - settled).count());
        }
        file << std::exchange(separator, ",\n") << "\"" << name << "\": {";
        for (std::size_t part = 0; part < samples.size(); ++part) {
            file << (part ? ", \"frame_ms\": [" : "\"update_ms\": [");
            for (std::size_t i = 0; i < samples[part].size(); ++i) file << (i ? "," : "") << samples[part][i];
            file << "]";
        }
        file << "}";
    };
    const auto press_at = [&](POINT at) {
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(at.x, at.y));
        SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(at.x, at.y));
    };
    const auto key = [&](WPARAM code) { SendMessageW(window, WM_KEYDOWN, code, 1); };
    const auto type = [&](const wchar_t* text) {
        for (; *text; ++text) SendMessageW(window, WM_CHAR, *text, 1);
    };
    const auto wheel = [&](POINT at, int notches) {
        ClientToScreen(window, &at);
        SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, notches * WHEEL_DELTA), MAKELPARAM(at.x, at.y));
    };
    const auto offset = [&](const char* id) { return app.runtime->scroll(id)->geometry.offset.y; };
    const auto rows = [&] { return app.workbench.prim_rows()->rows.size(); };
    const auto selects = [&](const char* path) {
        return app.workbench.selection() == pxr::SdfPathVector{pxr::SdfPath(path)};
    };
    const Step nothing = [] {};
    const auto count = options.frames;

    measure(
        "open", std::min(count, 3), nothing,
        [&] {
            app.requested.push_back(workbench::OpenStage{options.stage});
            app.execute_requested();
        },
        [&] { return rows() == 3 && app.message->read().empty(); });

    app.frame();
    const auto toggle = center(app, "prims-toggle-/Many"), many = center(app, "prims-item-/Many"),
               detailed = center(app, "prims-item-/Detailed"), tree = center(app, "prims"),
               search = center(app, "prim-search"), table = center(app, "properties");
    const auto expand = [&](bool expanded) {
        return [&, expanded] {
            if ((rows() > 3) != expanded) press_at(toggle);
        };
    };
    const auto selecting = [&](POINT at) { return [&, at] { press_at(at); }; };
    measure("frame, collapsed", count, nothing, nothing, [&] { return rows() == 3; });
    measure("expand", count, expand(false), expand(true), [&] { return rows() > 3; });
    const auto all = rows();
    measure("collapse", count, expand(true), expand(false), [&] { return rows() == 3; });
    expand(true)();
    app.dispatch_input();
    app.settle();
    app.frame();
    measure("frame, expanded", count, nothing, nothing, [&] { return rows() == all; });
    const auto first = center(app, "prims-item-/Many/Prim000000"), second = center(app, "prims-item-/Many/Prim000001");
    measure("select", count, selecting(first), selecting(second), [&] { return selects("/Many/Prim000001"); });
    measure(
        "scroll the tree", count, [&] { wheel(tree, 1000000); }, [&] { wheel(tree, -1); },
        [&] { return offset("prims") > 0; });
    measure(
        "scroll the tree to its end", count, [&] { wheel(tree, 1000000); }, [&] { wheel(tree, -1000000); },
        [&] { return offset("prims") > 0; });
    wheel(tree, 1000000);
    // A change on the stage that leaves the tree as it was, but reads its rows again.
    const auto stage = app.workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    const auto value = stage->GetPrimAtPath(pxr::SdfPath("/Detailed")).GetAttribute(pxr::TfToken("value000000"));
    double next = 0;
    auto revision = app.workbench.revision();
    measure(
        "change the stage", count, [&] { revision = app.workbench.revision(); }, [&] { value.Set(++next); },
        [&] { return app.workbench.revision() == revision + 1 && rows() == all; });
    // One that changes a row, and that the stage's bounds depend on.
    const auto third = stage->GetPrimAtPath(pxr::SdfPath("/Many/Prim000002"));
    measure(
        "deactivate a prim", count,
        [&] {
            third.SetActive(true);
            app.settle();
            revision = app.workbench.revision();
        },
        [&] { third.SetActive(false); }, [&] { return app.workbench.revision() == revision + 1 && rows() == all; });
    third.SetActive(true);
    const Step end_search = [&] {
        press_at(search);
        key(VK_ESCAPE);
    };
    measure(
        "search without a match", count, end_search, [&] { type(L"q"); },
        [&] { return app.workbench.prim_rows()->matches == 0; });
    measure(
        "search with many matches", count, end_search, [&] { type(L"p"); },
        [&] { return app.workbench.prim_rows()->matches == std::min(all - 3, workbench::PrimRows::match_limit); });
    measure(
        "end the search", count,
        [&] {
            if (app.workbench.prim_rows()->search.empty()) type(L"q");
        },
        [&] { key(VK_ESCAPE); }, [&] { return rows() == all; });
    wheel(tree, 1000000); // The end of a search reveals the selected prim.
    app.dispatch_input();
    app.frame();
    expand(false)();
    app.dispatch_input();
    app.settle();
    app.frame();

    const auto properties = [&] { return app.workbench.property_rows()->rows.size(); };
    measure("show properties", count, selecting(many), selecting(detailed), [&] { return selects("/Detailed"); });
    const auto listed = properties();
    measure(
        "scroll the properties", count, [&] { wheel(table, 1000000); }, [&] { wheel(table, -1); },
        [&] { return offset("properties") > 0; });
    double time = 0;
    measure(
        "change the time", count, [&] { wheel(table, 1000000); },
        [&] { require(app.workbench, workbench::SetTime{time = time < 48 ? time + 1 : 0}); },
        [&] {
            return take(app.runtime->semantic(authoring::table_cell_id("properties", "animated", "value"))).value ==
                   std::to_string(int(time));
        });
    file << ",\n\"prims\": " << all - 1 << ", \"properties\": " << listed << "\n}\n";
    app.report_errors();
    if (!file) throw std::runtime_error("Cannot write the benchmark's results");
}

void pick_benchmark(const Options& options) {
    constexpr int warmup = 8, columns = 10, rows = 5;
    Application app(options);
    fit_viewport(app, options);
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::ShowBoundingBoxes{{.shown = false}}); // Only the highlight is measured.
    app.settle();
    const auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
    const auto now = [] { return std::chrono::steady_clock::now(); };
    const auto draw = [&] {
        app.window.poll(false);
        if (!app.frame()) throw std::runtime_error("The window is not visible");
    };

    std::vector<double> picks, plain, highlighted;
    std::map<std::string, int> hits; // By the prim and the outermost instance.
    std::optional<workbench::Hit> hit;
    for (int i = 0; i < warmup + options.frames; ++i) {
        draw();
        const int cell = i * 37 % (columns * rows); // All of them in turn, and far from the last.
        const auto start = now();
        const auto found = app.pick((cell % columns + 0.5) / columns, (cell / columns + 0.5) / rows);
        const auto end = now();
        if (found) hit = found;
        if (i < warmup) continue;
        picks.push_back(ms(start, end));
        std::string name = "nothing";
        if (found) {
            name = found->prim.GetString();
            if (!found->instancers.empty()) name += " " + std::to_string(found->instancers.front().second);
        }
        ++hits[name];
    }
    if (!hit) throw std::runtime_error("The benchmark hit nothing");
    const auto frames = [&](std::vector<double>& samples) {
        app.settle();
        for (int i = 0; i < warmup; ++i) draw();
        auto last = now();
        for (int i = 0; i < options.frames; ++i) {
            draw();
            const auto end = now();
            samples.push_back(ms(last, end));
            last = end;
        }
    };
    frames(plain);
    require(app.workbench, workbench::SelectPrims{{hit->prim}});
    frames(highlighted);
    if (app.highlighted.empty()) throw std::runtime_error("The benchmark highlighted nothing");

    std::ofstream file(options.pick_benchmark);
    file << std::setprecision(6) << "{\n\"viewport\": [" << app.request.extent.width << "," << app.request.extent.height
         << "],\n\"hits\": {";
    const char* separator = "";
    for (const auto& [name, count] : hits)
        file << std::exchange(separator, ", ") << "\"" << name << "\": " << count; // Of the benchmark's own scenes.
    file << "}";
    const auto write = [&](const char* name, const std::vector<double>& samples) {
        file << ",\n\"" << name << "\": [";
        for (std::size_t i = 0; i < samples.size(); ++i) file << (i ? "," : "") << samples[i];
        file << "]";
    };
    write("pick_ms", picks);
    write("frame_ms", plain);
    write("highlighted_frame_ms", highlighted);
    file << "\n}\n";
    app.report_errors();
    if (!file) throw std::runtime_error("Cannot write the benchmark's results");
}

} // namespace kumiusd::benchmarks
