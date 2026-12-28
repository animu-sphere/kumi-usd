#pragma once

#include <application.hpp>
#include <array>
#include <cstdint>

namespace kumiusd::native {

using Color = std::array<std::uint8_t, 3>;

// Of a new workbench.
inline const auto background = workbench::color(workbench::DisplaySettings{}.background);

// For the checks that compare the view's pixels, which the heads-up display would cover in part.
inline const workbench::ShowHeadsUp without_heads_up{{.shown = false}};

Color encode_srgb(double red, double green, double blue);
// A highlighted color of the fixture, whose shapes only emit light. Storm mixes the highlight with the color before it
// adds the emission; for other renderers, OpenUSD mixes it with the image, in 8 bits.
Color highlighted_color(const Application& app, double red, double green, double blue);
// What tests/fixtures/flat_shapes.usda shows at a position in its camera's plane.
Color fixture_color(double x, double y, double time);
bool close(const Color& actual, const Color& expected, int tolerance = 1);
// The captured pixel at a position in [0, 1) of the viewport.
Color viewport_pixel(const Application& app, const win32::Capture& capture, double u, double v);
// Compares the viewport's pixels in a capture with the fixture, and checks that the UI surrounds it. The camera has moved
// by `pan` in the fixture's plane.
void check_frame(Application& app, VkExtent2D size, std::array<double, 2> pan = {});
// The image in the view, once the renderer has converged.
win32::Capture still_image(Application& app);
// The share of pixels with a channel that differs by more than 2 of 255.
double different(const win32::Capture& one, const win32::Capture& other);

} // namespace kumiusd::native
