#include "pixels.hpp"
#include "expect.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>

namespace kumiusd::native {

Color encode_srgb(double red, double green, double blue) {
    const auto encode = [](double linear) {
        const auto value = linear <= 0.0031308 ? linear * 12.92 : 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
        return std::uint8_t(std::lround(std::clamp(value, 0.0, 1.0) * 255));
    };
    return {encode(red), encode(green), encode(blue)};
}

Color highlighted_color(const Application& app, double red, double green, double blue) {
    if (app.renderer == hydra::storm()) return encode_srgb(red + 0.5, green + 0.5, blue);
    return encode_srgb((red + 1) / 2, (green + 1) / 2, blue / 2);
}

Color fixture_color(double x, double y, double time) {
    const auto left = -0.7 + time / 48;
    if (x >= left && x < left + 0.4 && y >= 0 && y < 0.4) return encode_srgb(1, 0.3, 0.02);
    if (y < -0.5) return encode_srgb(0.05, 0.4, 0.1);
    return encode_srgb(background[0], background[1], background[2]);
}

bool close(const Color& actual, const Color& expected, int tolerance) {
    for (std::size_t channel = 0; channel < 3; ++channel)
        if (std::abs(int(actual[channel]) - int(expected[channel])) > tolerance) return false;
    return true;
}

Color viewport_pixel(const Application& app, const win32::Capture& capture, double u, double v) {
    const auto& content = app.request.content;
    const auto x = std::size_t((content.origin.x + u * content.size.width) * app.window.scale());
    const auto y = std::size_t((content.origin.y + v * content.size.height) * app.window.scale());
    const auto* bytes = &capture.pixels[(y * capture.extent.width + x) * 4];
    return {bytes[0], bytes[1], bytes[2]};
}

void check_frame(Application& app, VkExtent2D size, std::array<double, 2> pan) {
    win32::Capture capture;
    expect(app.frame(&capture), "a visible window presents");
    expect(capture.extent.width == size.width && capture.extent.height == size.height,
           "the swapchain follows the window's size");
    const auto aspect = double(app.request.extent.width) / app.request.extent.height;
    int checked = 0, object = 0;
    // Samples stay clear of the shapes' edges.
    for (const double v : {0.2, 0.35, 0.45, 0.65, 0.9})
        for (double u = 0.01; u < 0.995; u += 0.01) {
            const auto x = (2 * u - 1) * aspect + pan[0], y = 1 - 2 * v + pan[1];
            const auto expected = fixture_color(x, y, app.workbench.time());
            bool interior = true;
            for (const double dx : {-0.02, 0.02})
                for (const double dy : {-0.02, 0.02})
                    interior &= fixture_color(x + dx, y + dy, app.workbench.time()) == expected;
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
            object += y >= 0 && y < 0.4 && expected != fixture_color(x, 0.5, app.workbench.time());
        }
    expect(checked >= 150 && object >= 8, "too few comparable samples");
    const auto* corner = &capture.pixels[(std::size_t(3) * capture.extent.width - 2) * 4];
    expect(corner[0] > 0 && corner[0] == corner[1] && corner[1] == corner[2], "the UI's background surrounds the view");
}

win32::Capture still_image(Application& app) {
    app.settle();
    app.frame();
    for (int i = 0; i < 30 && app.changed; ++i) app.frame();
    expect(!app.changed, "a still view converges before its image is read");
    auto image = app.viewport.read();
    expect(bool(image), "the view has an image");
    return std::move(*image);
}

double different(const win32::Capture& one, const win32::Capture& other) {
    expect(one.extent.width == other.extent.width && one.extent.height == other.extent.height,
           "both views have the same size");
    std::size_t count = 0;
    for (std::size_t i = 0; i < one.pixels.size(); i += 4) {
        bool same = true;
        for (std::size_t channel = 0; channel < 3; ++channel)
            same &= std::abs(int(one.pixels[i + channel]) - int(other.pixels[i + channel])) <= 2;
        count += !same;
    }
    return double(count) / std::max<std::size_t>(1, one.pixels.size() / 4);
}

} // namespace kumiusd::native
