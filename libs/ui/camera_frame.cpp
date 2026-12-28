#include <ui/camera_frame.hpp>
#include <ui/dispatch.hpp>
#include <algorithm>
#include <utility>
#include <vector>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using kumihimo::Color, kumihimo::Rect, kumihimo::Size;
using workbench::CameraMask;

namespace {

// usdview's colors at first.
constexpr float mask_shade = 0.1f, partial_opacity = 0.45f;
constexpr Color line_color{0, 0, 0, 1}, reticle_color{0, 0.7f, 1, 0.85f};

kumihimo::StyleDeclarations place(const Rect& at) {
    return {.width = kumihimo::Dimension::points(at.size.width),
            .height = kumihimo::Dimension::points(at.size.height),
            .position = kumihimo::Position::absolute,
            .left = std::optional(at.origin.x),
            .top = std::optional(at.origin.y)};
}

// Five marks along each edge, of which the second and fourth are longer.
std::vector<Rect> reticles(const Rect& frame, bool inside, bool outside) {
    constexpr float thickness = 2;
    std::vector<Rect> result;
    const auto [x, y] = frame.origin;
    const auto [width, height] = frame.size;
    for (int i = 1; i <= 5; ++i) {
        const float length = i % 2 ? 7.f : 15.f;
        const float in = inside ? length : 0, out = outside ? length : 0;
        const float across = x + width * float(i) / 6 - thickness / 2, down = y + height * float(i) / 6 - thickness / 2;
        result.push_back({{across, y - out}, {thickness, in + out}});
        result.push_back({{across, y + height - in}, {thickness, in + out}});
        result.push_back({{x - out, down}, {in + out, thickness}});
        result.push_back({{x + width - in, down}, {in + out, thickness}});
    }
    return result;
}

} // namespace

Rect fit_camera(Size view, double aspect) {
    const auto width = std::min(view.width, float(view.height * aspect));
    const auto height = std::min(view.height, float(view.width / aspect));
    return {{(view.width - width) / 2, (view.height - height) / 2}, {width, height}};
}

CameraFrame::CameraFrame(authoring::Runtime& runtime)
    : runtime_(runtime), shown_(runtime.state("camera-frame", std::optional<Shown>())) {}

authoring::Element CameraFrame::compose() const {
    std::vector<authoring::Element> parts;
    const auto fill = [&](const Rect& at, Color color) {
        auto style = place(at);
        style.background = color;
        parts.push_back(authoring::Box({}, {.style = std::move(style), .pointer_through = true}));
    };
    if (const auto shown = shown_.read()) {
        const auto& [view, frame, guides] = *shown;
        if (guides.mask != CameraMask::none) {
            const Color color{mask_shade, mask_shade, mask_shade,
                              guides.mask == CameraMask::full ? 1.f : partial_opacity};
            // The camera's part takes all of the width or all of the height.
            const auto [x, y] = frame.origin;
            if (x > 0) {
                fill({{0, 0}, {x, view.height}}, color);
                fill({{view.width - x, 0}, {x, view.height}}, color);
            }
            if (y > 0) {
                fill({{0, 0}, {view.width, y}}, color);
                fill({{0, view.height - y}, {view.width, y}}, color);
            }
        }
        if (guides.frame) {
            auto style = place(frame);
            style.border = kumihimo::Edges{1, 1, 1, 1};
            style.border_color = line_color;
            parts.push_back(
                authoring::Box({}, {.id = "camera-frame", .style = std::move(style), .pointer_through = true}));
        }
        if (guides.reticles_inside || guides.reticles_outside)
            for (const auto& mark : reticles(frame, guides.reticles_inside, guides.reticles_outside))
                fill(mark, reticle_color);
    }
    return authoring::Box(std::move(parts), {.id = "camera-guides",
                                             .style = {.overflow = kumihimo::Overflow::clip,
                                                       .width = kumihimo::Dimension::percent(100),
                                                       .height = kumihimo::Dimension::percent(100)},
                                             .pointer_through = true});
}

bool CameraFrame::show(const workbench::Workbench& workbench, Size view) {
    std::optional<Shown> next;
    const auto& guides = workbench.display().guides;
    if (workbench.stage() && view.width > 0 && view.height > 0 && guides != workbench::CameraGuides{})
        if (const auto aspect = workbench.camera_aspect()) next = Shown{view, fit_camera(view, *aspect), guides};
    if (shown_.read() == next) return false;
    take(runtime_.update([&](authoring::Change& change) { change.set(shown_, next); }));
    return true;
}

} // namespace kumiusd::ui
