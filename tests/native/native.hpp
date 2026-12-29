#pragma once

#include <options.hpp>

namespace kumiusd::native {

// The program's own checks, which operate its window, and are started by its command line. tests/native/CMakeLists.txt
// has the tests, except for the scene test. Each throws when something is not as expected.

// With a renderer that draws tests/fixtures/flat_shapes.usda.
void smoke(Options options);
// A renderer that improves its image over many frames is paused and stopped, and has settings of every type. It is that
// of the tests, whose grey says how many of its 40 samples it took.
void check_background_renderer(const Options& options);
// Files with Gaussian splats, which plugins read, are drawn by Merlin among meshes, and can be picked and
// read again. The stage is tests/fixtures/splats.usda, whose splats have a standard deviation of 0.1 and an opacity of
// 0.8.
void check_splats(Options options);
// Lotus draws tests/fixtures/flat_shapes.usda, improving its image over many frames.
void check_path_tracer(Options options);
// A person and an agent do the same on a published scene, each in a window of their own, and after every step both
// windows must have the same state and the same image. tests/scenes/run.py starts this.
void scene_test(Options options);

} // namespace kumiusd::native
