#include <workbench/workbench.hpp>
#include "stage_queries.hpp"
#include <algorithm>
#include <cmath>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

Result Workbench::run(const SetTime& command) {
    if (!std::isfinite(command.time)) return refused("The time is not a finite number");
    session_.time = command.time;
    return succeeded();
}

Result Workbench::run(const SetPlaying& command) {
    session_.playing = command.playing;
    return succeeded();
}

Result Workbench::run(const StepTime& command) {
    const auto range = playback_range();
    if (range.end <= range.start) return refused("The playback range is empty, so it has no frames to step through");
    if (command.frames == 0) return succeeded();
    // The positions count frames from the start of the range. A time that differs from a frame by rounding only is on it.
    constexpr double rounding = 1e-6;
    const auto length = frame_length();
    const auto count = std::floor((range.end - range.start) / length + rounding) + 1;
    const auto position = (session_.time - range.start) / length;
    const auto from = command.frames > 0 ? std::clamp(std::floor(position + rounding), -1., count - 1)
                                         : std::clamp(std::ceil(position - rounding), 0., count);
    const auto to = std::fmod(from + command.frames, count);
    session_.time = range.start + (to < 0 ? to + count : to) * length;
    return succeeded();
}

Result Workbench::run(const SetPlaybackRange& command) {
    const auto& range = command.range;
    if (!std::isfinite(range.start) || !std::isfinite(range.end))
        return refused("An end of the playback range is not a finite number");
    if (range.start > range.end) return refused("The playback range starts after its end");
    session_.range.reset();
    if (range != range_of(stage())) session_.range = range;
    session_.time = std::clamp(session_.time, range.start, range.end);
    return succeeded();
}

} // namespace kumiusd::workbench
