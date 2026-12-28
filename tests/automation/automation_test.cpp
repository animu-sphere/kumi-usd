// Records and repeats commands without a window, GPU or UI.
#include "../workbench/fake_renderer.hpp"
#include <automation/command_text.hpp>
#include <automation/command_trace.hpp>
#pragma warning(push, 0)
#include <pxr/base/js/json.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <chrono>
#include <filesystem>
#include <iostream>
#include <limits>
#include <source_location>
#include <sstream>
#include <stdexcept>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd::automation;
using namespace kumiusd::workbench;

namespace {

void check(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) throw std::runtime_error("Check failed at line " + std::to_string(where.line()));
}

template<class F> void check_throws(F&& run, std::source_location where = std::source_location::current()) {
    try {
        run();
    } catch (const std::runtime_error&) {
        return;
    }
    check(false, where);
}

// Every command, with arguments other than the defaults.
std::vector<Command> commands() {
    const SdfPath a("/A"), b("/A/B{set=choice}C"), property("/World/Object.points");
    return {OpenStage{"C:/\u5834\u6240/\"stage\".usda", a, false, {a, SdfPath("/B")}},
            ReopenStage{},
            ReloadLayers{},
            LoadPrims{{a}, false},
            SetVariant{a, "set", "choice\n\u2028"},
            SelectPrims{{a, SdfPath("/B")}, {{a, {0, 7, 2147483647}}}},
            SetPickMode{PickMode::prototypes},
            ShowPrimInfo{false},
            SelectProperty{"xformOp:translate"},
            ExpandPrim{a, false},
            SearchPrims{"\u691c\u7d22"},
            ShowPrimKinds{{false, true, true, true}},
            SliceValue{{4, INT64_MIN, -3}},
            SetTime{0.1},
            SetPlaying{true},
            StepTime{-2},
            SetPlaybackRange{{-1.5, 1e300}},
            UseCamera{a},
            OrbitCamera{1. / 3, -2},
            PanCamera{std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()},
            ZoomCamera{5e-324},
            FrameSelection{},
            ResetCamera{},
            SetShading{Shading::geometry_flat},
            SetComplexity{Complexity::very_high},
            ShowPurposes{{true, false, true}},
            SetLights{{false, false, true, false}},
            ShowBoundingBoxes{{false, false, false, true}},
            SetBackground{Background::white},
            ShowHeadsUp{{false, false, false, true, true}},
            ShowOutput{TfToken("depth")},
            SetRendererSettings{{{TfToken("flag"), true},
                                 {TfToken("whole"), -5},
                                 {TfToken("real"), 0.1f},
                                 {TfToken("text"), std::string("inf")}}},
            PauseRenderer{false},
            StopRenderer{false}};
}

void writes_every_command() {
    const auto all = commands();
    check(all.size() == std::variant_size_v<Command>);
    for (std::size_t i = 0; i < all.size(); ++i) {
        check(all[i].index() == i); // None is missing.
        const auto text = JsWriteToString(write_arguments(all[i]));
        const auto read = read_command(id(all[i]), JsParseString(text).GetJsObject());
        check(read.index() == i && JsWriteToString(write_arguments(read)) == text);
        // An argument that is not written would keep its default, and this would not tell.
        const auto defaults = write_arguments(read_command(id(all[i]), {}));
        for (const auto& [name, value] : write_arguments(all[i])) check(defaults.at(name) != value);
    }
    const auto time = [](const JsObject& arguments) {
        return std::get<SetTime>(read_command("time.set", arguments)).time;
    };
    check(time({{"time", JsValue(3)}}) == 3 && time({{"time", JsValue(0.1)}}) == 0.1);
    const auto settings =
        std::get<SetRendererSettings>(read_command("renderer.settings", write_arguments(all[all.size() - 3])));
    check(settings.values == std::get<SetRendererSettings>(all[all.size() - 3]).values); // Also their types.

    check_throws([] { read_command("stage.save", {}); });
    check_throws([] { read_command("time.set", {{"tiem", JsValue(1)}}); });
    check_throws([] { read_command("time.set", {{"time", JsValue("soon")}}); });
    check_throws([] { read_command("time.step", {{"frames", JsValue(1.5)}}); });
    check_throws([] { read_command("time.step", {{"frames", JsValue(std::int64_t(1) << 40)}}); });
    check_throws([] { read_command("camera.use", {{"camera", JsValue("not a path")}}); });
    check_throws([] { read_command("view.shading", {{"shading", JsValue("shiny")}}); });
    check_throws([] { read_command("selection.set", {{"instances", JsArray{}}}); });
    check_throws([] { read_command("renderer.settings", {{"values", JsArray{JsObject{{"key", JsValue("a")}}}}}); });
}

// A directory that goes away with its content.
struct Directory {
    Directory()
        : path(std::filesystem::temp_directory_path() /
               ("kumi-usd-automation-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        std::filesystem::create_directory(path);
    }
    ~Directory() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    std::filesystem::path path;
};

void repeats_a_session(const std::string& fixture) {
    const Directory directory;
    const auto file = directory.path / "trace.jsonl";
    const SdfPath object("/World/Object");
    FakeRenderer renderer;
    Workbench workbench;
    workbench.use(&renderer);
    {
        TraceRecorder recorder(file);
        recorder.record(workbench);
        workbench.execute({SetTime{1}, {}, Source::agent}); // Refused without a stage.
        workbench.execute({OpenStage{fixture}, {}, Source::command_line});
        workbench.camera();
        workbench.execute({SetPlaying{true}, {}, Source::person});
        workbench.advance(0.3);
        workbench.execute({StepTime{2}, {}, Source::person}); // Depends on the time that passed.
        workbench.execute({SelectPrims{{object}}, workbench.revision(), Source::agent});
        workbench.execute({SelectPrims{{}}, workbench.revision() + 1, Source::agent}); // Refused as outdated.
        workbench.execute({FrameSelection{}, {}, Source::person});
        workbench.execute({OrbitCamera{10, 20}, {}, Source::person});
        workbench.execute({SetRendererSettings{{{TfToken("text"), std::string("bad")}}}, {}, Source::person}); // Fails.
        workbench.execute({SetPlaying{false}, {}, Source::test});
        workbench.execute({ReopenStage{}, {}, Source::person});
        check(!recorder.failed());
        workbench.report_to({});
    }
    const auto entries = read_trace(file);
    check(entries.size() == 11);
    check(entries[0].result.outcome == Outcome::refused && entries[0].request.source == Source::agent &&
          entries[0].before == 0 && !entries[0].input);
    check(entries[1].input && entries[1].input->files == 1 && entries[1].before == 0 &&
          entries[1].result.revision == 1 && std::get<OpenStage>(entries[1].request.command).path == fixture);
    check(entries[3].time == 0.3 * 24 && entries[4].request.revision == 1);
    check(entries[5].result.outcome == Outcome::refused && entries[5].request.revision == 2 &&
          !entries[5].result.diagnostics.empty());
    check(entries[8].result.outcome == Outcome::failed);
    for (const auto& entry : entries) check(write_entry(read_entry(write_entry(entry))) == write_entry(entry));

    // With the stage elsewhere, and in a workbench that has gone through other revisions.
    const auto copy = directory.path / "flat_shapes.usda";
    std::filesystem::copy_file(fixture, copy);
    const auto repeat_in = [&](Workbench& other, FakeRenderer* with) {
        other.use(with);
        std::size_t called = 0;
        const auto differences = repeat(entries, other, copy.string(), [&](const TraceEntry&) { ++called; });
        check(called == entries.size());
        return differences;
    };
    FakeRenderer another;
    Workbench other;
    check(repeat_in(other, &another).empty());
    check(other.time() == workbench.time() && other.selection() == workbench.selection() &&
          other.camera() == workbench.camera() && !other.playing() && other.revision() == workbench.revision());
    const auto again = repeat_in(other, &another); // The first command now has a stage.
    check(again.size() == 1 && again[0].entry == 0);
    // Without a renderer, one command goes otherwise.
    Workbench without;
    const auto differences = repeat_in(without, nullptr);
    check(differences.size() == 1 && differences[0].entry == 8 && !differences[0].what.empty());

    // Another file at the same place is told, even if every command still works.
    std::ofstream(copy, std::ios::app) << "# More\n";
    Workbench changed;
    const auto of_file = repeat_in(changed, &another);
    check(of_file.size() == 2 && of_file[0].entry == 1 && of_file[1].entry == 10);
}

// What something else does to the stage cannot be repeated, and is told.
void tells_of_other_changes(const std::string& fixture) {
    const Directory directory;
    const auto file = directory.path / "trace.jsonl";
    Workbench workbench;
    TraceRecorder recorder(file);
    recorder.record(workbench);
    workbench.execute({OpenStage{fixture}});
    const SdfPath hidden("/World/Hidden");
    workbench.stage()->GetPrimAtPath(hidden).SetActive(false);
    workbench.execute({SelectPrims{{hidden}}});
    workbench.execute({ReloadLayers{}});
    const auto entries = read_trace(file);
    check(entries[1].before == 2);
    Workbench other;
    const auto differences = repeat(entries, other);
    check(!differences.empty() && differences[0].entry == 1);
}

void reads_only_traces() {
    const std::string head = R"({"trace":"kumi-usd commands","version":1})"
                             "\n";
    const auto line = write_entry({.request = {SetTime{2}, 4, Source::agent}, .before = 5, .time = 1.5}) + "\n";
    const auto read = [](const std::string& text) {
        std::istringstream stream(text);
        return read_trace(stream);
    };
    check(read(head).empty() && read(head + line + line).size() == 2);
    check(read(head + line + line.substr(0, 20)).size() == 1); // Cut off by a crash.
    check(read(head + line)[0].request.revision == 4 && read(head + line)[0].time == 1.5);
    check_throws([&] { read(""); });
    check_throws([&] { read(line); });
    check_throws([&] {
        read(R"({"trace":"kumi-usd commands","version":2})"
             "\n");
    });
    check_throws([&] { read(head + "{}\n"); });
    check_throws([&] { read(head + line.substr(0, 20) + "\n"); });
    check_throws([&] { read_trace(std::filesystem::path("there/is/no/such.jsonl")); });
    check_throws([&] { TraceRecorder(std::filesystem::path("there/is/no/such.jsonl")); });
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("Usage: automation_test <tests/fixtures/flat_shapes.usda>");
        writes_every_command();
        repeats_a_session(argv[1]);
        tells_of_other_changes(argv[1]);
        reads_only_traces();
        std::cout << "Automation test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
