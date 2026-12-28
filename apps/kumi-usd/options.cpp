#include "options.hpp"
#include "files.hpp"
#include <agent/connection.hpp>
#include <usd/opened_stage.hpp>
#include <win32/file_dialog.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#pragma warning(pop)
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace kumiusd {

Options parse(const std::vector<std::string>& arguments) {
    const std::runtime_error usage(
        "Usage: kumi-usd [--camera <prim path>] [--unloaded] [--mask <prim path>[,<prim path>...]]\n"
        "                [--renderer <plugin ID>] [--trace <new file>] [--agent <name>] [<stage>]\n"
        "       kumi-usd --repeat <file from --trace> [--renderer <plugin ID>] <stage>\n"
        "       kumi-usd --smoke [--renderer <plugin ID>] <tests/fixtures/flat_shapes.usda>\n"
        "       kumi-usd --smoke --splats <directory with splat files> --renderer <plugin ID> <tests/fixtures/splats.usda>\n"
        "       kumi-usd --scene-test <empty directory> --subject <prim path> <variant set> <variant>\n"
        "                [--renderer <plugin ID>] <stage from tests/scenes/run.py>\n"
        "       kumi-usd --benchmark <output.json> [--viewport <width>x<height>] [--frames <count>] [--no-vsync]\n"
        "                [--camera <prim path>] [--renderer <plugin ID>] <stage>\n"
        "       kumi-usd --interaction-benchmark <output.json> [--frames <count>] [--no-vsync]\n"
        "                [--renderer <plugin ID>] <stage from benchmarks/interaction/make_scene.py>\n"
        "       kumi-usd --pick-benchmark <output.json> [--viewport <width>x<height>] [--frames <count>] [--no-vsync]\n"
        "                [--camera <prim path>] [--renderer <plugin ID>] <stage>\n"
        "       kumi-usd --version");
    Options options;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const auto& argument = arguments[i];
        const bool last = i + 1 == arguments.size();
        if (argument == "--smoke") {
            options.smoke = true;
        } else if (argument == "--splats" && !last) {
            options.splats = path_of(arguments[++i]);
        } else if (argument == "--camera" && !last && pxr::SdfPath::IsValidPathString(arguments[i + 1])) {
            options.camera = pxr::SdfPath(arguments[++i]);
        } else if (argument == "--unloaded") {
            options.payloads = false;
        } else if (argument == "--mask" && !last) {
            // Separated as for usdview.
            for (const auto& path : pxr::TfStringTokenize(arguments[++i], ", ")) {
                if (!pxr::SdfPath::IsValidPathString(path)) throw usage;
                options.mask.emplace_back(path);
            }
            if (options.mask.empty()) throw usage;
        } else if (argument == "--renderer" && !last) {
            options.renderer = pxr::TfToken(arguments[++i]);
            options.renderer_given = true;
        } else if (argument == "--benchmark" && !last) {
            options.benchmark = path_of(arguments[++i]);
        } else if (argument == "--interaction-benchmark" && !last) {
            options.interaction_benchmark = path_of(arguments[++i]);
        } else if (argument == "--pick-benchmark" && !last) {
            options.pick_benchmark = path_of(arguments[++i]);
        } else if (argument == "--scene-test" && !last) {
            options.scene_test = path_of(arguments[++i]);
        } else if (argument == "--subject" && i + 3 < arguments.size() &&
                   pxr::SdfPath::IsValidPathString(arguments[i + 1])) {
            options.subject = pxr::SdfPath(arguments[++i]);
            options.variant_set = arguments[++i];
            options.variant = arguments[++i];
        } else if (argument == "--trace" && !last) {
            options.trace = path_of(arguments[++i]);
        } else if (argument == "--agent" && !last && agent::valid_name(arguments[i + 1])) {
            options.agents = arguments[++i];
        } else if (argument == "--repeat" && !last) {
            options.repeat = path_of(arguments[++i]);
        } else if (argument == "--viewport" && !last &&
                   sscanf_s(arguments[i + 1].c_str(), "%dx%d", &options.viewport_width, &options.viewport_height) ==
                       2 &&
                   options.viewport_width > 0 && options.viewport_height > 0) {
            ++i;
        } else if (argument == "--frames" && !last && sscanf_s(arguments[i + 1].c_str(), "%d", &options.frames) &&
                   options.frames > 0) {
            ++i;
        } else if (argument == "--no-vsync") {
            options.vsync = false;
        } else if (last && !argument.starts_with("--")) {
            options.stage = argument;
        } else {
            throw usage;
        }
    }
    // Started from the desktop, for example.
    if (options.stage.empty() && options.repeat.empty() && !options.smoke && options.scene_test.empty() &&
        options.benchmark.empty() && options.interaction_benchmark.empty() && options.pick_benchmark.empty()) {
        const auto path = win32::choose_file(nullptr, L"Stages", usd::stage_extensions(), {});
        if (!path) return {};
        const auto name = path->u8string();
        options.stage.assign(name.begin(), name.end());
    }
    if (options.stage.empty() || (!options.splats.empty() && !options.smoke) ||
        options.scene_test.empty() != options.subject.IsEmpty() ||
        (!options.repeat.empty() && !options.trace.empty()) ||
        (options.smoke && (!options.camera.IsEmpty() || !options.payloads || !options.mask.empty())))
        throw usage;
    return options;
}

} // namespace kumiusd
