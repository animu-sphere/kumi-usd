// Records and repeats commands without a window, GPU or UI.
#include "../workbench/fake_renderer.hpp"
#include <automation/agent.hpp>
#include <automation/command_text.hpp>
#include <automation/command_trace.hpp>
#pragma warning(push, 0)
#include <pxr/imaging/hd/retainedDataSource.h>
#include <pxr/imaging/hd/retainedSceneIndex.h>
#include <pxr/imaging/hd/sceneIndex.h>
#include <pxr/base/js/json.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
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
            SetVisibility{{a}, Visibility::from_files},
            ResetVisibility{},
            ActivatePrims{{a}, false},
            SetDrawMode{{a}, ModelDrawMode::from_files},
            ShowGuides{{a}, false},
            SelectPrims{{a, SdfPath("/B")}, {{a, {0, 7, 2147483647}}}},
            SetPickMode{PickMode::prototypes},
            ShowPrimInfo{false},
            SelectProperty{"xformOp:translate"},
            ExpandPrim{a, false},
            ExpandToDepth{ExpandToDepth::all},
            SearchPrims{"\u691c\u7d22"},
            ShowPrimKinds{{false, true, true, true}},
            UseDisplayNames{false},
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
            ToggleFramedView{},
            ResetCamera{},
            SetFieldOfView{35.5},
            SetClipping{{false, 0.25, 1e6}},
            LockAspect{1.85},
            ShowCameraGuides{{CameraMask::partial, true, true, true}},
            SetShading{Shading::geometry_flat},
            SetComplexity{Complexity::very_high},
            ShowPurposes{{true, false, true}},
            SetLights{{false, false, true, false}},
            ShowBoundingBoxes{{false, false, false, true}},
            SetBackground{Background::white},
            ShowHeadsUp{{false, false, false, true, true}},
            ShowOutput{TfToken("depth")},
            UseRenderer{TfToken("SomeRendererPlugin")},
            SetRendererSettings{{{TfToken("flag"), true},
                                 {TfToken("whole"), -5},
                                 {TfToken("real"), 0.1f},
                                 {TfToken("text"), std::string("inf")}}},
            PauseRenderer{false},
            StopRenderer{false},
            SetDebugFlag{"SDF_CHANGES", false}};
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
        std::get<SetRendererSettings>(read_command("renderer.settings", write_arguments(all[all.size() - 4])));
    check(settings.values == std::get<SetRendererSettings>(all[all.size() - 4]).values); // Also their types.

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
    workbench.grant({.view_state = Permission::allow});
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
        workbench.execute({UseRenderer{TfToken("second")}, {}, Source::person});
        workbench.execute({SetRendererSettings{{{TfToken("size"), 9}}}, {}, Source::person});
        check(!recorder.failed());
        workbench.report_to({});
    }
    const auto entries = read_trace(file);
    check(entries.size() == 13);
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
    check(another.current == "second" && another.all == renderer.all);
    another = {};
    check(other.time() == workbench.time() && other.selection() == workbench.selection() &&
          other.camera() == workbench.camera() && !other.playing() && other.revision() == workbench.revision());
    const auto again = repeat_in(other, &another); // The first command now has a stage.
    check(again.size() == 1 && again[0].entry == 0);
    // Without a renderer, its commands go otherwise.
    Workbench without;
    const auto differences = repeat_in(without, nullptr);
    check(differences.size() == 3 && differences[0].entry == 8 && !differences[0].what.empty() &&
          differences[1].entry == 11 && differences[2].entry == 12);

    // Another file at the same place is told, even if every command still works.
    std::ofstream(copy, std::ios::app) << "# More\n";
    Workbench changed;
    another = {};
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

// ---- Agents ------------------------------------------------------------------------------------------------------

// Every text in this scene that its author chose contains `Evil`.
constexpr auto evil_scene = R"(#usda 1.0
(
    defaultPrim = "Evil"
    upAxis = "Evil"
)
def EvilType "Evil" (
    kind = "Evil"
    doc = "Evil"
    customData = { string Evil = "Evil" }
    variants = { string EvilSet = "EvilA" }
    prepend variantSets = "EvilSet"
    prepend references = </EvilOther>
)
{
    custom string evil:Evil = "Evil"
    custom string[] evil:Evils = ["Evil", "Evil"]
    custom rel evil:EvilTargets = </Evil>
    custom double evil:EvilCurve.spline = {
        1: 5; post held,
        2: 6; post held,
    }
    variantSet "EvilSet" = {
        "EvilA" {
            def "EvilChild"
            {
            }
        }
        "EvilB" {
        }
    }
}
def "EvilOther" (
    doc = "Evil"
)
{
}
)";

// Nothing outside of "asset" contains it. Returns how often it is inside.
std::size_t count_evil(const JsValue& value, bool in_asset = false) {
    std::size_t count = 0;
    const auto text = [&](const std::string& each) {
        if (each.find("Evil") == std::string::npos) return;
        if (!in_asset) throw std::runtime_error("Outside of \"asset\": " + each);
        ++count;
    };
    if (value.IsString()) text(value.GetString());
    if (value.IsArray())
        for (const auto& each : value.GetJsArray()) count += count_evil(each, in_asset);
    if (value.IsObject())
        for (const auto& [name, each] : value.GetJsObject()) {
            text(name);
            count += count_evil(each, in_asset || name == "asset");
        }
    return count;
}

JsObject member(const JsObject& object, const char* name) { return object.at(name).GetJsObject(); }
JsObject result_of(const JsObject& reply, std::source_location where = std::source_location::current()) {
    check(reply.size() == 1 && reply.contains("result"), where);
    return member(reply, "result");
}
std::string outcome_of(const JsObject& reply, std::source_location where = std::source_location::current()) {
    return result_of(reply, where).at("outcome").GetString();
}
void check_error(const JsObject& reply, const char* why, std::source_location where = std::source_location::current()) {
    check(reply.size() == 1 && reply.contains("error"), where);
    const auto error = member(reply, "error");
    check(error.at("why").GetString() == why && !error.at("reason").GetString().empty(), where);
}
JsObject run_of(const char* command, JsObject arguments = {}) {
    return {{"command", JsValue(command)}, {"arguments", std::move(arguments)}};
}

// A window that has always just shown the stage.
struct Window : kumiusd::inspection::Host {
    explicit Window(const Workbench& workbench) : workbench(workbench) {}
    kumiusd::inspection::Observed<kumiusd::inspection::Frame> last_frame() const override {
        return kumiusd::inspection::Frame{.id = 1, .revision = workbench.revision()};
    }
    kumiusd::inspection::Observed<kumiusd::inspection::Presentation> presentation() const override {
        return kumiusd::inspection::Unavailable{kumiusd::inspection::Unavailable::Why::unsupported, "Not here"};
    }
    const Workbench& workbench;
};

struct Session {
    Session() { workbench.use(&renderer); }
    FakeRenderer renderer;
    Workbench workbench;
    kumiusd::inspection::DiagnosticLog log;
    Window window{workbench};
    kumiusd::inspection::Observer observer{workbench, log, &window};
};

void keeps_asset_text_apart() {
    const auto layer = SdfLayer::CreateAnonymous("Evil.usda");
    check(layer->ImportFromString(evil_scene));
    Session session;
    auto& workbench = session.workbench;
    check(workbench.execute({OpenStage{layer->GetIdentifier()}}).outcome == Outcome::succeeded);
    workbench.camera();
    const SdfPath prim("/Evil");
    check(workbench.execute({SelectPrims{{prim}}}).outcome == Outcome::succeeded);
    check(workbench.execute({SelectProperty{"evil:Evil"}}).outcome == Outcome::succeeded);
    const auto bad = workbench.execute({SelectPrims{{SdfPath("/EvilNowhere")}}});
    session.log.add({.source = kumiusd::inspection::LoggedDiagnostic::Source::command,
                     .command = "selection.set",
                     .message = "Evil",
                     .revision = workbench.revision()});
    check(bad.outcome == Outcome::refused);
    workbench.grant({.read = true, .view_state = Permission::allow});

    Agent agent(workbench, session.observer);
    // Replies survive being written, and hold the scene's texts only where they belong.
    const auto evil_in = [&](const char* operation, const JsObject& arguments = {}) {
        const auto reply = agent.call(operation, arguments);
        result_of(reply);
        return count_evil(JsParseString(JsWriteToString(reply)));
    };
    const auto at = [](const char* path) { return JsObject{{"path", JsValue(path)}}; };
    check(evil_in("observe.session") >= 3 && evil_in("observe.stage") >= 3);
    check(evil_in("observe.prims") == 5 && evil_in("observe.prims", {{"count", JsValue(2)}}) == 4); // The root is one.
    check(evil_in("observe.properties", at("/Evil")) >= 8);
    check(evil_in("observe.value", at("/Evil.evil:Evil")) >= 2);
    check(evil_in("observe.value", at("/Evil.evil:Evils")) >= 3);
    check(evil_in("observe.value", at("/Evil.evil:EvilTargets")) >= 2);
    check(evil_in("observe.value", at("/Evil.evil:EvilCurve")) >= 1);
    check(evil_in("observe.metadata", at("/Evil")) >= 4);
    check(evil_in("observe.layers", at("/Evil.evil:Evil")) >= 3);
    check(evil_in("observe.composition", at("/Evil")) >= 3);
    check(evil_in("observe.diagnostics") == 1);

    // Hydra's names can come from the scene too.
    const auto scene = HdRetainedSceneIndex::New();
    const TfToken name("Evil");
    scene->AddPrims({{prim, name,
                      HdRetainedContainerDataSource::New(
                          name, HdRetainedTypedSampledDataSource<std::string>::New("Evil"), TfToken("Evil2"),
                          HdRetainedTypedSampledDataSource<VtStringArray>::New(VtStringArray{"Evil", "Evil"}))}});
    HdSceneIndexNameRegistry::GetInstance().RegisterNamedSceneIndex("Evil", scene);
    const auto in_hydra = [](const char* source = nullptr) {
        JsObject query{{"prim", JsValue("/Evil")}, {"count", JsValue(1)}};
        if (source) query["source"] = JsArray{JsValue(source)};
        return query;
    };
    check(evil_in("observe.hydra_scenes") == 2);              // Its key and its name.
    check(evil_in("observe.hydra_prims") == 3);               // The index, the path and the type.
    check(evil_in("observe.hydra_sources", in_hydra()) == 5); // Also the index and the prim for the next page.
    check(evil_in("observe.hydra_value", in_hydra("Evil")) == 4);
    check(evil_in("observe.hydra_value", in_hydra("Evil2")) == 7);
    const auto elements = result_of(agent.call("observe.hydra_value", in_hydra("Evil2")));
    const auto second = result_of(agent.call("observe.hydra_value", member(member(elements, "asset"), "next")));
    check(second.at("first").GetUInt64() == 1 && !member(second, "asset").contains("next") &&
          second.at("array").GetBool() && second.at("complete").GetBool());
    count_evil(agent.call("observe.hydra_value", in_hydra("EvilNone")));
    count_evil(agent.call("observe.hydra_prims", {{"index", JsValue("EvilNone")}}));
    check_error(agent.call("observe.hydra_value", {{"source", JsValue("Evil")}}), "invalid");

    // What the list of flags says is what the command takes.
    const auto flag = [&] {
        const auto rows = result_of(agent.call("observe.debug_flags", {{"name", JsValue("USD_CHANGES")}})).at("rows");
        return rows.GetJsArray().at(0).GetJsObject();
    };
    check(!flag().at("on").GetBool());
    check(outcome_of(agent.call("command.run", run_of("debug.flag", {{"name", flag().at("name")}}))) == "succeeded");
    check(flag().at("on").GetBool());
    check(workbench.execute({SetDebugFlag{"USD_CHANGES", false}}).outcome == Outcome::succeeded);
    const auto some = result_of(agent.call("observe.debug_flags", {{"count", JsValue(1)}}));
    check(result_of(agent.call("observe.debug_flags", member(member(some, "asset"), "next"))).at("rows") !=
          some.at("rows"));

    count_evil(agent.call("command.run", run_of("selection.set", {{"paths", JsArray{JsValue("/EvilNowhere")}}})));
    count_evil(agent.call("observe.properties", at("/EvilNowhere")));
    count_evil(agent.call("observe.properties", at("Evil Evil")));
    count_evil(agent.call("Evil", {{"Evil", JsValue("Evil")}}));
    count_evil(agent.call("observe.prims", {{"Evil", JsValue("Evil")}}));
    count_evil(agent.call("command.run", run_of("Evil")));

    // The arguments for the next page are used as they are, and reach every prim once.
    std::vector<std::string> paths;
    JsObject query{{"count", JsValue(1)}};
    for (int i = 0; i < 20; ++i) {
        const auto page = result_of(agent.call("observe.prims", query));
        for (const auto& row : page.at("rows").GetJsArray())
            paths.push_back(member(row.GetJsObject(), "asset").at("path").GetString());
        const auto asset = member(page, "asset");
        if (!asset.contains("next")) break;
        query = member(asset, "next");
    }
    check(std::ranges::find(paths, "/Evil/EvilChild") != paths.end());
    std::ranges::sort(paths);
    check(std::ranges::adjacent_find(paths) == paths.end());
    auto page = at("/Evil.evil:Evils");
    page["count"] = JsValue(1);
    page = member(member(result_of(agent.call("observe.value", page)), "asset"), "next");
    const auto last = result_of(agent.call("observe.value", page));
    check(last.at("first").GetUInt64() == 1 && !member(last, "asset").contains("next"));
    workbench.stage()->GetPrimAtPath(prim).SetActive(false);
    check_error(agent.call("observe.value", page), "outdated");
    workbench.settle();
    check_error(agent.call("observe.value", page), "outdated");
}

void does_only_what_is_permitted(const std::string& fixture) {
    Session session;
    auto& workbench = session.workbench;
    Agent agent(workbench, session.observer);
    const auto open = run_of("stage.open", {{"path", JsValue(fixture)}});
    const auto time = [](double to) { return run_of("time.set", {{"time", JsValue(to)}}); };

    // Nothing at first, and people need no permission.
    check(outcome_of(agent.call("command.run", open)) == "refused" && !workbench.stage());
    check_error(agent.call("observe.session", {}), "not_permitted");
    check(workbench.execute({OpenStage{fixture}, {}, Source::person}).outcome == Outcome::succeeded);
    check(outcome_of(agent.call("command.run", time(3))) == "refused" && workbench.time() == 0);

    // Each kind by itself.
    workbench.grant({.view_state = Permission::allow});
    check(outcome_of(agent.call("command.run", time(3))) == "succeeded" && workbench.time() == 3);
    check(outcome_of(agent.call("command.run", open)) == "refused");
    check(outcome_of(agent.call("command.run", run_of("variant.set"))) == "refused");
    check_error(agent.call("observe.session", {}), "not_permitted");
    workbench.grant({.read = true});
    result_of(agent.call("observe.session", {}));
    check(outcome_of(agent.call("command.run", time(4))) == "refused" && workbench.time() == 3);

    // An agent learns what there is, with arguments that it can send back.
    workbench.grant({.view_state = Permission::allow, .edit = Permission::ask});
    const auto listed = result_of(agent.call("command.list", {})).at("commands").GetJsArray();
    check(listed.size() == std::variant_size_v<Command>);
    for (const auto& each : listed) {
        const auto& command = each.GetJsObject();
        JsObject defaults;
        for (const auto& [name, argument] : member(command, "arguments"))
            defaults[name] = argument.GetJsObject().at("default");
        const auto read = read_command(command.at("command").GetString(), defaults);
        const auto expected = kind(read) == Kind::view_state ? "allow" : kind(read) == Kind::edit ? "ask" : "refuse";
        check(command.at("permission").GetString() == expected);
    }

    // A malformed request is no command, and says what is wrong.
    check_error(agent.call("command.run", {}), "invalid");
    check_error(agent.call("command.run", run_of("time.set", {{"tiem", JsValue(1)}})), "invalid");
    auto claims = time(5);
    claims["approved"] = JsValue(true); // An agent cannot say so itself.
    check_error(agent.call("command.run", claims), "invalid");
    check_error(agent.call("command.list", {{"all", JsValue(true)}}), "invalid");
    check_error(agent.call("permissions.grant", {}), "unknown_operation");
    auto outdated = time(5);
    outdated["based_on"] = JsValue(workbench.revision() + 1);
    check(outcome_of(agent.call("command.run", outdated)) == "refused" && workbench.time() == 3);
}

void waits_for_a_person(const std::string& fixture) {
    Session session;
    auto& workbench = session.workbench;
    check(workbench.execute({OpenStage{fixture}}).outcome == Outcome::succeeded);
    Agent agent(workbench, session.observer);
    const Permissions asking{.view_state = Permission::ask};
    workbench.grant(asking);
    const auto ask = [&](double to) {
        const auto reply = agent.call("command.run", run_of("time.set", {{"time", JsValue(to)}}));
        check(outcome_of(reply) == "waiting");
        return result_of(reply).at("request").GetUInt64();
    };
    const auto of = [](std::uint64_t id) { return JsObject{{"request", JsValue(id)}}; };
    const auto now = [&](std::uint64_t id) { return outcome_of(agent.call("command.result", of(id))); };

    const auto first = ask(1), second = ask(2), third = ask(3);
    check(workbench.time() == 0 && agent.waiting().size() == 3 && now(first) == "waiting");
    check(agent.waiting().front().request.revision == workbench.revision());
    check(agent.decide(first, true).outcome == Outcome::succeeded && workbench.time() == 1);
    check(agent.decide(second, false).outcome == Outcome::refused && workbench.time() == 1);
    check(outcome_of(agent.call("command.withdraw", of(third))) == "refused" && agent.waiting().empty());
    check(now(first) == "succeeded" && now(second) == "refused" && now(third) == "refused");
    check(outcome_of(agent.call("command.withdraw", of(first))) == "succeeded"); // Too late.
    check_error(agent.call("command.result", of(99)), "missing");
    check(workbench.permissions() == asking);

    // Approval holds for the stage as it was, and within what is permitted when it comes.
    const auto stale = ask(4);
    workbench.stage()->GetPrimAtPath(SdfPath("/World/Hidden")).SetActive(false);
    check(agent.decide(stale, true).outcome == Outcome::refused && workbench.time() == 1);
    const auto forbidden = ask(5);
    workbench.grant({});
    check(agent.decide(forbidden, true).outcome == Outcome::refused && workbench.time() == 1);
    workbench.grant(asking);
    const auto denied = ask(6);
    workbench.grant({.view_state = Permission::allow});
    check(agent.decide(denied, false).outcome == Outcome::refused && workbench.time() == 1);
    check(workbench.permissions().view_state == Permission::allow);

    // Neither what waits nor what is kept grows without end.
    workbench.grant(asking);
    for (std::size_t i = 0; i < Agent::waiting_limit; ++i) ask(double(i));
    check_error(agent.call("command.run", run_of("time.set")), "busy");
    while (!agent.waiting().empty()) agent.decide(agent.waiting().front().id, false);
    for (std::size_t i = 0; i < Agent::kept_results; ++i) agent.decide(ask(7), false);
    check_error(agent.call("command.result", of(first)), "missing");
}

void records_agents(const std::string& fixture) {
    const Directory directory;
    const auto file = directory.path / "trace.jsonl";
    Session session;
    auto& workbench = session.workbench;
    TraceRecorder recorder(file);
    recorder.record(workbench);
    {
        Agent agent(workbench, session.observer);
        recorder.record(agent);
        workbench.execute({OpenStage{fixture}, {}, Source::person});
        const auto time = [](double to) { return run_of("time.set", {{"time", JsValue(to)}}); };
        agent.call("command.run", time(1)); // Refused.
        agent.call("observe.stage", {});    // Not permitted.
        workbench.grant({.read = true, .view_state = Permission::ask});
        agent.call("observe.stage", {});
        agent.call("command.run", time(2));
        agent.call("command.run", time(3));
        agent.call("command.run", time(4)); // Still waits when the agent goes.
        agent.decide(1, true);
        agent.decide(2, false);
    }
    workbench.report_to({});
    std::ifstream stream(file);
    std::vector<JsObject> calls;
    for (std::string line; std::getline(stream, line);)
        if (auto object = JsParseString(line).GetJsObject(); object.contains("call")) calls.push_back(object);
    check(calls.size() == 6 && calls[0].at("call").GetString() == "command.run" && calls[0].at("answered").GetBool());
    check(!calls[1].at("answered").GetBool() && member(calls[1], "error").at("why").GetString() == "not_permitted");
    check(calls[2].at("answered").GetBool());

    const auto entries = read_trace(file);
    check(entries.size() == 5 && !entries[0].permission);
    check(entries[1].permission == Permission::refuse && entries[1].result.outcome == Outcome::refused);
    check(entries[2].permission == Permission::ask && entries[2].request.approved &&
          entries[2].result.outcome == Outcome::succeeded);
    for (const auto i : {3, 4})
        check(entries[i].permission == Permission::ask && !entries[i].request.approved &&
              entries[i].result.outcome == Outcome::refused);

    // Each command gets the permission it had, and nothing stays permitted.
    Workbench other;
    check(repeat(entries, other).empty() && other.time() == 2 && other.permissions() == Permissions{});
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("Usage: automation_test <tests/fixtures/flat_shapes.usda>");
        writes_every_command();
        repeats_a_session(argv[1]);
        tells_of_other_changes(argv[1]);
        reads_only_traces();
        keeps_asset_text_apart();
        does_only_what_is_permitted(argv[1]);
        waits_for_a_person(argv[1]);
        records_agents(argv[1]);
        std::cout << "Automation test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
