#include <ui/heads_up.hpp>
#include <workbench/value_text.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <array>
#include <cstdio>
#include <string_view>

namespace kumiusd::ui {

namespace {

constexpr std::size_t type_limit = 20; // An asset can invent any number of types.

template<class... Values> std::string format(const char* pattern, Values... values) {
    std::array<char, 64> text{};
    std::snprintf(text.data(), text.size(), pattern, values...);
    return text.data();
}

std::string milliseconds(const std::optional<double>& value) {
    return value ? format("%.2f ms", *value) : "not measured";
}

// In units of 1000, as in usdview.
std::string bytes(std::size_t count) {
    constexpr std::array units{"B", "KB", "MB", "GB", "TB"};
    auto value = double(count);
    std::size_t unit = 0;
    for (; value >= 1000 && unit + 1 < units.size(); ++unit) value /= 1000;
    return format(unit ? "%.2f %s" : "%.0f %s", value, units[unit]);
}

std::string complexity(workbench::Complexity value) {
    constexpr std::array names{"Low", "Medium", "High", "Very High"};
    return names.at(std::size_t(value));
}

class Lines {
public:
    void add(std::string_view name, const std::string& value) {
        if (!text_.empty()) text_ += '\n';
        text_ += name;
        text_ += ": ";
        text_ += value;
    }
    std::string take() { return std::move(text_); }

private:
    std::string text_;
};

std::string describe(const workbench::SubtreeCounts& counts, double time) {
    Lines lines;
    lines.add("Prims", std::to_string(counts.prims));
    std::size_t listed = 0;
    for (const auto& [type, count] : counts.types) {
        if (++listed > type_limit) continue;
        lines.add(type.empty() ? "Typeless" : workbench::one_line(type), std::to_string(count));
    }
    if (listed > type_limit) lines.add("Other types", std::to_string(listed - type_limit));
    lines.add("CVs", std::to_string(counts.curve_points));
    lines.add("Verts", std::to_string(counts.vertices));
    lines.add("Faces", std::to_string(counts.faces));
    if (counts.animated && counts.time != time)
        lines.add("Geometry at time", kumihimo::authoring::format_number(counts.time));
    return lines.take();
}

} // namespace

HeadsUpText heads_up(const workbench::Workbench& workbench, const RenderFigures& figures) {
    const auto& shown = workbench.display().heads_up;
    HeadsUpText result;
    if (!shown.shown) return result;

    Lines renderer;
    const auto* controls = workbench.renderer();
    renderer.add("Hydra", figures.renderer + (controls && controls->paused()    ? " (paused)"
                                              : controls && controls->stopped() ? " (stopped)"
                                                                                : ""));
    renderer.add("Hgi", figures.hgi);
    renderer.add("Size", std::to_string(figures.width) + " x " + std::to_string(figures.height));
    if (const auto& output = workbench.display().output; output != workbench::DisplaySettings{}.output)
        renderer.add("AOV", output.GetString());
    result.renderer = renderer.take();

    if (shown.camera) {
        const auto& camera = workbench.scene_camera();
        Lines view;
        view.add("Camera", camera.IsEmpty() ? "Free" : camera.GetName());
        view.add("Complexity", complexity(workbench.display().complexity));
        result.view = view.take();
    }

    Lines measured;
    if (shown.gpu) {
        measured.add("GPU scene span", milliseconds(figures.gpu_span));
        measured.add("GPU renderer", milliseconds(figures.gpu_renderer));
        const auto& memory = figures.memory;
        measured.add("GPU memory", memory ? bytes(memory->total) : "not reported");
        if (memory)
            for (const auto& [name, part] : {std::pair{"  primvars", memory->primvars},
                                             {"  topology", memory->topology},
                                             {"  shaders", memory->shaders},
                                             {"  textures", memory->textures}})
                if (part) measured.add(name, bytes(*part));
        measured.add("Samples done", figures.samples ? workbench::one_line(*figures.samples) : "not reported");
    }
    if (shown.performance) {
        measured.add("Render (CPU)", milliseconds(figures.render));
        const auto& interval = figures.interval;
        measured.add("Playback", !workbench.animating()      ? "stopped"
                                 : interval && *interval > 0 ? format("%.2f ms (%.2f FPS)", *interval, 1000 / *interval)
                                                             : "not measured");
    }
    result.figures = measured.take();

    if (shown.subtree) result.subtree = describe(*workbench.subtree_counts(), workbench.time());
    return result;
}

} // namespace kumiusd::ui
