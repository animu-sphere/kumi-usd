// Composition root. M0: a GPU-produced test pattern shown through a Kumihimo external texture in a Win32 window, all
// on the Vulkan device that OpenUSD's Hgi created.
#include "test_pattern.hpp"
#include <hgi_vulkan/device.hpp>
#include <win32/presenter.hpp>
#include <win32/window.hpp>
#include <kumihimo/default_fonts/font_roles.hpp>
#include <kumihimo/fonts_builtin/builtin_font_shaper.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace kumiusd;
namespace ui = kumihimo::authoring;

namespace {

constexpr float window_shade = 0.12f;

template<class T> T take(kumihimo::Result<T> result) {
    if (!result) {
        std::string message = "Kumihimo rejected an update";
        for (const auto& error : result.diagnostics)
            message += "\n  " + error.code + " at " + error.path + ": " + error.message;
        throw std::runtime_error(message);
    }
    return std::move(*result.value);
}

ui::Element Workbench(ui::Binding<bool> animate, ui::Value<std::string> caption) {
    const kumihimo::Color text{0.85f, 0.87f, 0.9f, 1};
    return ui::Column(
        {ui::Row({ui::Text("KumiUSD", {.id = "title", .style = {.color = text}}),
                  ui::Checkbox("Animate", animate).id("animate").padding(4, 8).background({0.75f, 0.82f, 0.95f, 1})})
             .id("toolbar")
             .padding(8)
             .gap(16),
         ui::ExternalTextureView("Viewport", "viewport",
                                 {ui::Text(caption, {.id = "caption",
                                                     .style = {.margin = kumihimo::Edges{8, 8, 8, 8},
                                                               .color = kumihimo::Color{1, 1, 1, 1},
                                                               .stack_horizontal = kumihimo::Align::start,
                                                               .stack_vertical = kumihimo::Align::start}})},
                                 {.node = {.id = "viewport", .style = {.grow = 1.f}}})},
        {.id = "workbench", .style = {.background = kumihimo::Color{window_shade, window_shade, window_shade, 1}}});
}

std::filesystem::path executable_directory() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
    return std::filesystem::path(path).parent_path();
}

class Application {
public:
    Application()
        : window(L"KumiUSD", 1280, 720), device{hgi.instance(), hgi.physical_device(), hgi.device(),
                                                hgi.graphics_queue(), hgi.graphics_queue_family()},
          pattern(device), presenter(device, window.handle(), executable_directory() / "shaders", fonts) {
        kumihimo::set_font_roles(theme, take(kumihimo::default_fonts::register_default_fonts(fonts)));
        runtime.emplace(
            ui::RuntimeOptions{.viewport = {1280, 720}, .text = &fonts, .theme = &theme}); // Resized by frame().
        animate = runtime->state("animate", true);
        caption = runtime->state("caption", std::string());
        take(runtime->mount(Workbench(ui::bind(*animate), *caption)));
        window.redraw = [this] { frame(); };
    }

    void dispatch_input() {
        for (const auto& event : window.take_input()) {
            const bool key = std::holds_alternative<kumihimo::FocusNext>(event.data) ||
                             std::holds_alternative<kumihimo::FocusPrevious>(event.data) ||
                             std::holds_alternative<kumihimo::Activate>(event.data);
            changed |= take(runtime->dispatch(event, key ? kumihimo::CommandSource::keyboard
                                                         : kumihimo::CommandSource::pointer))
                           .replaced;
        }
    }

    // Presents one frame. False when the window has no area to show it in.
    bool frame(win32::Capture* capture = nullptr) {
        const auto started = presenter.begin();
        if (!started) return false;
        const auto scale = window.scale();
        const auto extent = presenter.extent();
        const kumihimo::Size logical{float(extent.width) / scale, float(extent.height) / scale};
        if (runtime->viewport() != logical) take(runtime->resize(logical));

        request = viewport_request(scale);
        const auto text = std::to_string(request.extent.width) + " x " + std::to_string(request.extent.height);
        if (caption->read() != text) take(runtime->update([&](ui::Change& change) { change.set(*caption, text); }));
        if (request.visible) {
            const auto image =
                pattern.render(presenter, *started, {request.extent.width, request.extent.height}, phase);
            take(runtime->bind_external_textures({{"viewport", image, request.extent}}));
        }
        presenter.end(runtime->frame(), logical, scale, capture);
        changed = false;
        return true;
    }

    void run() {
        auto last = std::chrono::steady_clock::now();
        while (!window.closed()) {
            const bool moving = animate->read() && !window.minimized();
            window.poll(!moving && !changed); // An idle window sleeps until a message arrives.
            dispatch_input();
            const auto now = std::chrono::steady_clock::now();
            if (moving) phase += std::chrono::duration<double>(now - last).count() / 4;
            last = now;
            changed |= window.take_exposed();
            if ((moving || changed) && !window.closed() && !frame()) changed = false; // Shown again by WM_SIZE.
        }
    }

    // Declared in construction order: each object is destroyed before what it borrows.
    hgi_vulkan::Device hgi;
    win32::Window window;
    win32::VulkanDevice device;
    kumihimo::BuiltinFontShaper fonts;
    TestPattern pattern;
    win32::Presenter presenter;
    kumihimo::Theme theme;
    std::optional<ui::Runtime> runtime;
    std::optional<kumihimo::Signal<bool>> animate;
    std::optional<kumihimo::Signal<std::string>> caption;
    kumihimo::ExternalTextureRequest request; // The viewport's, as last presented.
    double phase = 0;
    bool changed = true;

private:
    kumihimo::ExternalTextureRequest viewport_request(float scale) const {
        auto requests = take(runtime->external_texture_requests(scale));
        if (requests.size() != 1) throw std::logic_error("The workbench shows exactly one viewport");
        return std::move(requests.front());
    }
};

// ---- Smoke test --------------------------------------------------------------------------------------------------

void expect(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error("Smoke test: " + message);
}

void expect_no_errors(Application& app, const char* when) {
    const auto errors = app.hgi.take_errors();
    for (const auto& error : errors) std::cerr << error << '\n';
    expect(errors.empty(), std::string("OpenUSD or Vulkan validation reported errors ") + when);
}

// Proves that validation errors reach take_errors(), so that their absence later means something.
void expect_validation(Application& app) {
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.minLod = 1; // Invalid: greater than maxLod.
    VkSampler sampler = VK_NULL_HANDLE;
    vkCreateSampler(app.device.device, &info, nullptr, &sampler);
    vkDestroySampler(app.device.device, sampler, nullptr);
    expect(!app.hgi.take_errors().empty(), "validation is off; set HGIVULKAN_DEBUG=1 and install the Khronos layer");
}

// Compares the viewport's pixels in a capture with the pattern, and checks that the UI surrounds it.
void check_frame(Application& app, VkExtent2D size) {
    win32::Capture capture;
    expect(app.frame(&capture), "a visible window presents");
    expect(capture.extent.width == size.width && capture.extent.height == size.height,
           "the swapchain follows the window's size");
    const auto pixel = [&](std::uint32_t x, std::uint32_t y) {
        const auto* bytes = &capture.pixels[(std::size_t(y) * capture.extent.width + x) * 4];
        return TestPattern::Color{bytes[0], bytes[1], bytes[2]};
    };
    const auto scale = app.window.scale();
    const auto& content = app.request.content;
    int checked = 0;
    // Samples stay clear of the caption at the top left and of the pattern's edges.
    for (const double y : {0.2, 0.4, 0.65, 0.9})
        for (const double x : {0.05, 0.35, 0.5, 0.65, 0.95}) {
            const auto expected = TestPattern::expected(x, y, app.phase);
            bool interior = true;
            for (const double dx : {-0.01, 0.01})
                for (const double dy : {-0.01, 0.01})
                    interior &= TestPattern::expected(x + dx, y + dy, app.phase) == expected;
            if (!interior) continue;
            const auto actual = pixel(std::uint32_t((content.origin.x + x * content.size.width) * scale),
                                      std::uint32_t((content.origin.y + y * content.size.height) * scale));
            for (std::size_t channel = 0; channel < 3; ++channel)
                expect(std::abs(int(actual[channel]) - int(expected[channel])) <= 1,
                       "the viewport differs from the pattern at " + std::to_string(x) + ", " + std::to_string(y));
            ++checked;
        }
    expect(checked >= 12, "too few comparable samples");
    const auto corner = pixel(capture.extent.width - 2, 2);
    expect(corner[0] > 0 && corner[0] == corner[1] && corner[1] == corner[2], "the UI's background surrounds the view");
}

void resize(Application& app, VkExtent2D size) {
    RECT frame{0, 0, LONG(size.width), LONG(size.height)};
    AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(app.window.handle()));
    SetWindowPos(app.window.handle(), nullptr, 0, 0, frame.right - frame.left, frame.bottom - frame.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    app.window.poll(false);
}

void smoke() {
    std::uint64_t frames = 0;
    {
        Application app;
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(app.device.physical_device, &properties);
        std::cout << "Device: " << properties.deviceName << ", from HgiVulkan\n";
        expect_no_errors(app, "during startup");
        expect_validation(app);

        app.window.poll(false);
        check_frame(app, {1280, 720});
        // Overlapping frames, with the pattern moving, and no readback.
        const auto before = app.presenter.counters();
        for (int i = 0; i < 60; ++i) {
            app.phase += 1.0 / 120;
            app.window.poll(false);
            expect(app.frame(), "an animated frame presents");
        }
        const auto after = app.presenter.counters();
        expect(after.frames == before.frames + 60 && after.capture_readbacks == before.capture_readbacks,
               "ordinary frames read nothing back");
        expect(after.glyph_uploads <= before.glyph_uploads + win32::Presenter::frames_in_flight,
               "unchanged text uploads no glyphs");
        check_frame(app, {1280, 720});
        expect_no_errors(app, "in steady frames");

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
        // Frames are still in flight when the application shuts down.
        app.frame();
        frames = app.presenter.counters().frames;
    }
    std::cout << "Smoke test passed: " << frames << " frames, no validation errors\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        if (argc == 2 && std::string_view(argv[1]) == "--smoke")
            smoke();
        else if (argc == 1)
            Application().run();
        else
            throw std::runtime_error("Usage: kumi-usd [--smoke]");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
