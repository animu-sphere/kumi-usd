#pragma once

#include <options.hpp>

namespace kumiusd::benchmarks {

// Each measures the window and writes its raw samples to the file that the options name. The run.py of
// benchmarks/usdview_comparison, benchmarks/interaction and benchmarks/picking start these.

// Draws the stage's integer time codes in turn, as benchmarks/usdview_comparison/usdview_benchmark.py does in usdview.
void benchmark(const Options& options);
// Operates the panels on a stage from benchmarks/interaction/make_scene.py, by input to the window. Each sample is the
// time from the input until its commands are executed and the panels have their new state, and then until the frame that
// shows it is submitted.
void interaction_benchmark(const Options& options);
// Picks all over a still image, each time after a frame that the GPU may still draw, and then draws the image with and
// without a highlight.
void pick_benchmark(const Options& options);

} // namespace kumiusd::benchmarks
