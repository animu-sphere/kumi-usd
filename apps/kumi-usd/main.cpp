// Composition root. M0: a USD stage that a Hydra renderer draws, shown through a Kumihimo external texture in a Win32
// window, all on the Vulkan device that OpenUSD's Hgi created.
#include "viewport.hpp"
#include <hgi_vulkan/device.hpp>
#include <win32/presenter.hpp>
#include <win32/window.hpp>
#include <kumihimo/default_fonts/font_roles.hpp>
#include <kumihimo/fonts_builtin/builtin_font_shaper.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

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

void report_errors(hgi_vulkan::Device& hgi) {
    for (const auto& error : hgi.take_errors()) std::cerr << error << '\n';
}

pxr::UsdStageRefPtr open_stage(hgi_vulkan::Device& hgi, const std::string& path) {
    auto stage = pxr::UsdStage::Open(path);
    if (!stage) {
        report_errors(hgi);
        throw std::runtime_error("Cannot open the stage " + path);
    }
    return stage;
}

// OpenUSD takes paths as UTF-8, whatever the system's code page.
std::string utf8(const wchar_t* text) {
    std::string result(std::size_t(WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), int(result.size()), nullptr, nullptr);
    result.pop_back(); // The terminator.
    return result;
}

struct Options {
    std::string stage;
    pxr::SdfPath camera; // Empty for a free camera that frames the stage.
    pxr::TfToken renderer = hydra::storm();
    bool smoke = false;
};

std::filesystem::path executable_directory() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
    return std::filesystem::path(path).parent_path();
}

class Application {
public:
    explicit Application(const Options& options)
        : stage(open_stage(hgi, options.stage)), window(L"KumiUSD", 1280, 720),
          device{hgi.instance(), hgi.physical_device(), hgi.device(), hgi.graphics_queue(),
                 hgi.graphics_queue_family()},
          viewport(hgi, device, stage, options.camera, options.renderer),
          presenter(device, window.handle(), executable_directory() / "shaders", fonts) {
        kumihimo::set_font_roles(theme, take(kumihimo::default_fonts::register_default_fonts(fonts)));
        runtime.emplace(
            ui::RuntimeOptions{.viewport = {1280, 720}, .text = &fonts, .theme = &theme}); // Resized by frame().
        animate = runtime->state("animate", true);
        caption = runtime->state("caption", std::string());
        take(runtime->mount(Workbench(ui::bind(*animate), *caption)));
        time = stage->GetStartTimeCode();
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
            const auto image = viewport.render(presenter, *started, {request.extent.width, request.extent.height},
                                               pxr::UsdTimeCode(time));
            take(runtime->bind_external_textures({{"viewport", image, request.extent}}));
        }
        presenter.end(runtime->frame(), logical, scale, capture);
        changed = request.visible && !viewport.converged();
        return true;
    }

    // Moves the time forward, repeating the stage's range.
    void advance(double seconds) {
        const auto start = stage->GetStartTimeCode(), length = stage->GetEndTimeCode() - start;
        if (length > 0) time = start + std::fmod(time - start + seconds * stage->GetTimeCodesPerSecond(), length);
    }

    void run() {
        auto last = std::chrono::steady_clock::now();
        while (!window.closed()) {
            const bool moving =
                animate->read() && !window.minimized() && stage->GetEndTimeCode() > stage->GetStartTimeCode();
            window.poll(!moving && !changed); // An idle window sleeps until a message arrives.
            dispatch_input();
            const auto now = std::chrono::steady_clock::now();
            if (moving) advance(std::chrono::duration<double>(now - last).count());
            last = now;
            changed |= window.take_exposed();
            if ((moving || changed) && !window.closed() && !frame()) changed = false; // Shown again by WM_SIZE.
            report_errors(hgi);
        }
    }

    // Declared in construction order: each object is destroyed before what it borrows.
    hgi_vulkan::Device hgi;
    pxr::UsdStageRefPtr stage;
    win32::Window window;
    win32::VulkanDevice device;
    kumihimo::BuiltinFontShaper fonts;
    Viewport viewport;
    win32::Presenter presenter;
    kumihimo::Theme theme;
    std::optional<ui::Runtime> runtime;
    std::optional<kumihimo::Signal<bool>> animate;
    std::optional<kumihimo::Signal<std::string>> caption;
    kumihimo::ExternalTextureRequest request; // The viewport's, as last presented.
    double time = 0;                          // In the stage's time codes.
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
    // HgiVulkan 26.08 compiles compute shaders to SPIR-V 1.6, which states their size as LocalSizeId, but does not
    // enable the maintenance4 feature that this requires.
    constexpr auto known = "VUID-RuntimeSpirv-LocalSizeId-06434";
    bool clean = true;
    for (const auto& error : app.hgi.take_errors())
        if (error.find(known) == std::string::npos) {
            std::cerr << error << '\n';
            clean = false;
        }
    expect(clean, std::string("OpenUSD or Vulkan validation reported errors ") + when);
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

using Color = std::array<std::uint8_t, 3>;

Color encode_srgb(double red, double green, double blue) {
    const auto encode = [](double linear) {
        const auto value = linear <= 0.0031308 ? linear * 12.92 : 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
        return std::uint8_t(std::lround(std::clamp(value, 0.0, 1.0) * 255));
    };
    return {encode(red), encode(green), encode(blue)};
}

const auto& background = hydra::SceneRenderer::background;

// What tests/fixtures/flat_shapes.usda shows at a position in its camera's plane.
Color fixture_color(double x, double y, double time) {
    const auto left = -0.7 + time / 48;
    if (x >= left && x < left + 0.4 && y >= 0 && y < 0.4) return encode_srgb(1, 0.3, 0.02);
    if (y < -0.5) return encode_srgb(0.05, 0.4, 0.1);
    return encode_srgb(background[0], background[1], background[2]);
}

bool close(const Color& actual, const Color& expected) {
    for (std::size_t channel = 0; channel < 3; ++channel)
        if (std::abs(int(actual[channel]) - int(expected[channel])) > 1) return false;
    return true;
}

// The captured pixel at a position in [0, 1) of the viewport.
Color viewport_pixel(const Application& app, const win32::Capture& capture, double u, double v) {
    const auto& content = app.request.content;
    const auto x = std::size_t((content.origin.x + u * content.size.width) * app.window.scale());
    const auto y = std::size_t((content.origin.y + v * content.size.height) * app.window.scale());
    const auto* bytes = &capture.pixels[(y * capture.extent.width + x) * 4];
    return {bytes[0], bytes[1], bytes[2]};
}

// Compares the viewport's pixels in a capture with the fixture, and checks that the UI surrounds it.
void check_frame(Application& app, VkExtent2D size) {
    win32::Capture capture;
    expect(app.frame(&capture), "a visible window presents");
    expect(capture.extent.width == size.width && capture.extent.height == size.height,
           "the swapchain follows the window's size");
    const auto aspect = double(app.request.extent.width) / app.request.extent.height;
    int checked = 0, object = 0;
    // Samples stay clear of the caption at the top left and of the shapes' edges.
    for (const double v : {0.2, 0.35, 0.45, 0.65, 0.9})
        for (double u = 0.02; u < 1; u += 0.02) {
            const auto x = (2 * u - 1) * aspect, y = 1 - 2 * v;
            const auto expected = fixture_color(x, y, app.time);
            bool interior = true;
            for (const double dx : {-0.02, 0.02})
                for (const double dy : {-0.02, 0.02}) interior &= fixture_color(x + dx, y + dy, app.time) == expected;
            if (!interior) continue;
            const auto actual = viewport_pixel(app, capture, u, v);
            if (!close(actual, expected)) {
                std::string message =
                    "the viewport differs from the fixture at " + std::to_string(u) + ", " + std::to_string(v) + ":";
                for (std::size_t i = 0; i < 3; ++i)
                    message += " " + std::to_string(actual[i]) + "/" + std::to_string(expected[i]);
                expect(false, message);
            }
            ++checked;
            object += y >= 0 && y < 0.4 && expected != fixture_color(x, 0.5, app.time);
        }
    expect(checked >= 150 && object >= 8, "too few comparable samples");
    const auto* corner = &capture.pixels[(std::size_t(3) * capture.extent.width - 2) * 4];
    expect(corner[0] > 0 && corner[0] == corner[1] && corner[1] == corner[2], "the UI's background surrounds the view");
}

// Merlin's cumulative transfer counters, from its Hydra render statistics.
struct MerlinTransfers {
    explicit MerlinTransfers(const pxr::VtDictionary& statistics) {
        const auto read = [&](const char* key, auto& value) {
            const auto found = statistics.find(key);
            expect(found != statistics.end() && found->second.IsHolding<std::decay_t<decltype(value)>>(),
                   std::string("Merlin does not report ") + key);
            value = found->second.UncheckedGet<std::decay_t<decltype(value)>>();
        };
        read("hgi_transfer_mode", mode);
        read("hgi_fallback_reason", fallback);
        read("hgi_gpu_copy_count", copies);
        read("hgi_gpu_copy_bytes", copied_bytes);
        read("hgi_cpu_upload_count", cpu[0]);
        read("hgi_cpu_download_count", cpu[1]);
        read("cpu_readback_aov_count", cpu[2]);
    }

    std::string mode, fallback;
    std::uint64_t copies = 0, copied_bytes = 0;
    std::array<std::uint64_t, 3> cpu{}; // Uploads, downloads and readbacks.
};

// Merlin's images reached Hydra by copies on the GPU alone.
MerlinTransfers check_merlin_transfers(const Application& app) {
    const MerlinTransfers transfers(app.viewport.statistics());
    expect(transfers.mode == "gpu-copy" && transfers.fallback == "none",
           "Merlin copies on the GPU, not by " + transfers.mode + " because of " + transfers.fallback);
    expect(transfers.cpu == std::array<std::uint64_t, 3>{}, "Merlin moves no image through the CPU");
    return transfers;
}

// Every frame copied each output once. OpenUSD asks renderers other than Storm for depth and IDs besides color, of which
// Merlin provides depth, prim ID and instance ID. Each has 4 bytes per pixel.
void check_merlin_copies(const Application& app, const MerlinTransfers& before, std::uint64_t frames) {
    const auto after = check_merlin_transfers(app);
    const auto copies = after.copies - before.copies, bytes = after.copied_bytes - before.copied_bytes;
    const auto& extent = app.request.extent;
    std::cout << "Merlin: " << copies << " GPU copies, " << bytes << " bytes in " << frames << " frames of "
              << extent.width << " x " << extent.height << "; no CPU transfers\n";
    expect(copies == frames * 4 && bytes == copies * extent.width * extent.height * 4,
           "Merlin copies each output once in every frame");
}

void resize(Application& app, VkExtent2D size) {
    RECT frame{0, 0, LONG(size.width), LONG(size.height)};
    AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(app.window.handle()));
    SetWindowPos(app.window.handle(), nullptr, 0, 0, frame.right - frame.left, frame.bottom - frame.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    app.window.poll(false);
}

// The free camera frames the fixture: its large ground is in the middle, and nothing is at the upper corners.
void check_free_camera(Options options) {
    options.camera = {};
    Application app(options);
    app.window.poll(false);
    win32::Capture capture;
    expect(app.frame(&capture), "the free camera's view presents");
    expect(close(viewport_pixel(app, capture, 0.5, 0.5), fixture_color(0, -1, 0)), "the free camera sees the stage");
    expect(close(viewport_pixel(app, capture, 0.97, 0.03), fixture_color(0, 0.9, 0)), "the stage fits the view");
    expect_no_errors(app, "with the free camera");
}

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

        app.window.poll(false);
        check_frame(app, {1280, 720});
        // Overlapping frames, with the object moving, and no readback.
        const bool merlin = options.renderer == "HdMerlinRendererPlugin";
        std::optional<MerlinTransfers> transfers;
        if (merlin) transfers.emplace(app.viewport.statistics());
        const auto before = app.presenter.counters();
        for (int i = 0; i < 60; ++i) {
            app.advance(1.0 / 60);
            app.window.poll(false);
            expect(app.frame(), "an animated frame presents");
        }
        const auto after = app.presenter.counters();
        expect(after.frames == before.frames + 60 && after.capture_readbacks == before.capture_readbacks,
               "ordinary frames read nothing back");
        expect(after.glyph_uploads <= before.glyph_uploads + win32::Presenter::frames_in_flight,
               "unchanged text uploads no glyphs");
        if (merlin) check_merlin_copies(app, *transfers, 60);
        check_frame(app, {1280, 720});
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
        frames = app.presenter.counters().frames;
    }
    check_free_camera(options);
    std::cout << "Smoke test passed: " << frames << " frames, no unexpected validation errors\n";
}

Options parse(const std::vector<std::string>& arguments) {
    const std::runtime_error usage(
        "Usage: kumi-usd [--camera <prim path>] [--renderer <plugin ID>] <stage>\n"
        "       kumi-usd --smoke [--renderer <plugin ID>] <tests/fixtures/flat_shapes.usda>");
    Options options;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const auto& argument = arguments[i];
        const bool last = i + 1 == arguments.size();
        if (argument == "--smoke") {
            options.smoke = true;
        } else if (argument == "--camera" && !last && pxr::SdfPath::IsValidPathString(arguments[i + 1])) {
            options.camera = pxr::SdfPath(arguments[++i]);
        } else if (argument == "--renderer" && !last) {
            options.renderer = pxr::TfToken(arguments[++i]);
        } else if (last && !argument.starts_with("--")) {
            options.stage = argument;
        } else {
            throw usage;
        }
    }
    if (options.stage.empty() || (options.smoke && !options.camera.IsEmpty())) throw usage;
    return options;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        std::vector<std::string> arguments;
        for (int i = 1; i < argc; ++i) arguments.push_back(utf8(argv[i]));
        const auto options = parse(arguments);
        if (options.smoke)
            smoke(options);
        else
            Application(options).run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
