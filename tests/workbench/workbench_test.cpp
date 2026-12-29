// Exercises the stage session through its commands, without a window, GPU or UI.
#include "fake_renderer.hpp"
#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/base/gf/frustum.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/references.h>
#include <pxr/usd/usd/relationship.h>
#include <pxr/usd/usd/variantSets.h>
#include <pxr/usd/usdGeom/camera.h>
#include <pxr/usd/usdGeom/cube.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdGeom/xform.h>
#pragma warning(pop)
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <random>
#include <source_location>
#include <stdexcept>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd::workbench;
using kumiusd::usd::Diagnostic;

namespace {

void check(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) throw std::runtime_error("Check failed at line " + std::to_string(where.line()));
}

void check_refused(Workbench& workbench, const Request& request,
                   std::source_location where = std::source_location::current()) {
    const auto stage = workbench.stage();
    const auto selection = workbench.selection();
    const auto time = workbench.time();
    const auto playing = workbench.playing();
    const auto range = workbench.stage() ? workbench.playback_range() : TimeRange{};
    const auto revision = workbench.revision();
    const auto property = workbench.property();
    const auto rows = workbench.prim_rows();
    const auto properties = workbench.property_rows();
    const auto value = workbench.value_rows();
    const auto scene_camera = workbench.scene_camera();
    const auto camera = stage ? workbench.camera() : GfCamera();
    const auto result = workbench.execute(request);
    check(result.outcome == Outcome::refused && !result.diagnostics.empty(), where);
    check(result.revision == revision && workbench.revision() == revision && workbench.stage() == stage &&
              workbench.selection() == selection && workbench.property() == property && workbench.time() == time &&
              workbench.playing() == playing && (!workbench.stage() || workbench.playback_range() == range) &&
              workbench.prim_rows() == rows && workbench.property_rows() == properties &&
              workbench.value_rows() == value && workbench.scene_camera() == scene_camera &&
              (!stage || workbench.camera() == camera),
          where);
}

void check_succeeds(Workbench& workbench, const Request& request,
                    std::source_location where = std::source_location::current()) {
    const auto result = workbench.execute(request);
    check(result.outcome == Outcome::succeeded && result.revision == workbench.revision(), where);
}

const SdfPath object("/World/Object"), ground("/World/Ground");

void declares_commands() {
    check(id(OpenStage{}) == "stage.open" && kind(OpenStage{}) == Kind::external_access);
    check(id(ReopenStage{}) == "stage.reopen" && kind(ReopenStage{}) == Kind::external_access);
    check(id(ReloadLayers{}) == "stage.reload" && kind(ReloadLayers{}) == Kind::external_access);
    check(id(LoadPrims{}) == "prims.load" && kind(LoadPrims{}) == Kind::external_access);
    check(id(SetVisibility{}) == "prims.visibility" && kind(SetVisibility{}) == Kind::edit);
    check(id(SetDrawMode{}) == "prims.draw_mode" && kind(SetDrawMode{}) == Kind::edit);
    check(id(ActivatePrims{}) == "prims.activate" && kind(ActivatePrims{}) == Kind::edit);
    check(id(ResetVisibility{}) == "prims.reset_visibility" && kind(ResetVisibility{}) == Kind::edit);
    check(id(ShowGuides{}) == "prims.guides" && kind(ShowGuides{}) == Kind::edit);
    check(id(SetVariant{}) == "variant.set" && kind(SetVariant{}) == Kind::edit);
    check(id(SelectPrims{}) == "selection.set" && kind(SelectPrims{}) == Kind::view_state);
    check(id(SetPickMode{}) == "pick.mode" && kind(SetPickMode{}) == Kind::view_state);
    check(id(ShowPrimInfo{}) == "pick.info" && kind(ShowPrimInfo{}) == Kind::view_state);
    check(id(SelectProperty{}) == "property.select" && kind(SelectProperty{}) == Kind::view_state);
    check(id(ExpandToDepth{}) == "prims.expand_to_depth" && kind(ExpandToDepth{}) == Kind::view_state);
    check(id(ExpandPrim{}) == "prims.expand" && kind(ExpandPrim{}) == Kind::view_state);
    check(id(SearchPrims{}) == "prims.search" && kind(SearchPrims{}) == Kind::view_state);
    check(id(UseDisplayNames{}) == "prims.use_display_names" && kind(UseDisplayNames{}) == Kind::view_state);
    check(id(ShowPrimKinds{}) == "prims.show" && kind(ShowPrimKinds{}) == Kind::view_state);
    check(id(SliceValue{}) == "value.slice" && kind(SliceValue{}) == Kind::view_state);
    check(id(StepTime{}) == "time.step" && kind(StepTime{}) == Kind::view_state);
    check(id(SetPlaybackRange{}) == "playback.range" && kind(SetPlaybackRange{}) == Kind::view_state);
    check(id(SetTime{}) == "time.set" && kind(SetTime{}) == Kind::view_state);
    check(id(SetPlaying{}) == "playback.set" && kind(SetPlaying{}) == Kind::view_state);
    check(id(UseCamera{}) == "camera.use" && kind(UseCamera{}) == Kind::view_state);
    check(id(SetFieldOfView{}) == "camera.fov" && kind(SetFieldOfView{}) == Kind::view_state);
    check(id(SetClipping{}) == "camera.clipping" && kind(SetClipping{}) == Kind::view_state);
    check(id(LockAspect{}) == "camera.aspect" && kind(LockAspect{}) == Kind::view_state);
    check(id(ShowCameraGuides{}) == "view.camera_guides" && kind(ShowCameraGuides{}) == Kind::view_state);
    check(id(SetShading{}) == "view.shading" && kind(SetShading{}) == Kind::view_state);
    check(id(SetComplexity{}) == "view.complexity" && kind(SetComplexity{}) == Kind::view_state);
    check(id(ShowPurposes{}) == "view.purposes" && kind(ShowPurposes{}) == Kind::view_state);
    check(id(SetLights{}) == "view.lights" && kind(SetLights{}) == Kind::view_state);
    check(id(ShowBoundingBoxes{}) == "view.boxes" && kind(ShowBoundingBoxes{}) == Kind::view_state);
    check(id(SetBackground{}) == "view.background" && kind(SetBackground{}) == Kind::view_state);
    check(id(ShowHeadsUp{}) == "view.hud" && kind(ShowHeadsUp{}) == Kind::view_state);
    check(id(ShowOutput{}) == "view.aov" && kind(ShowOutput{}) == Kind::view_state);
    check(id(UseRenderer{}) == "renderer.use" && kind(UseRenderer{}) == Kind::view_state);
    check(id(SetRendererSettings{}) == "renderer.settings" && kind(SetRendererSettings{}) == Kind::view_state);
    check(id(PauseRenderer{}) == "renderer.pause" && kind(PauseRenderer{}) == Kind::view_state);
    check(id(StopRenderer{}) == "renderer.stop" && kind(StopRenderer{}) == Kind::view_state);
    check(id(SetDebugFlag{}) == "debug.flag" && kind(SetDebugFlag{}) == Kind::view_state);
    check(id(OrbitCamera{}) == "camera.orbit" && kind(OrbitCamera{}) == Kind::view_state);
    check(id(PanCamera{}) == "camera.pan" && kind(PanCamera{}) == Kind::view_state);
    check(id(ZoomCamera{}) == "camera.zoom" && kind(ZoomCamera{}) == Kind::view_state);
    check(id(FrameSelection{}) == "camera.frame" && kind(FrameSelection{}) == Kind::view_state);
    check(id(ResetCamera{}) == "camera.reset" && kind(ResetCamera{}) == Kind::view_state);
}

void opens(const std::string& fixture) {
    Workbench workbench;
    check(!workbench.stage() && workbench.revision() == 0 && !workbench.animating());
    workbench.settle();
    workbench.advance(1);
    check_refused(workbench, {SelectPrims{}});
    check_refused(workbench, {SetPlaying{true}});
    check_refused(workbench, {OpenStage{}});

    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.stage() && workbench.revision() == 1 && workbench.time() == 0);
    check_succeeds(workbench, {SelectPrims{{object}}});
    check_succeeds(workbench, {SetTime{12}});

    // A failed open keeps the session.
    const auto stage = workbench.stage();
    const auto failed = workbench.execute({OpenStage{fixture + ".missing.usda"}});
    check(failed.outcome == Outcome::failed && failed.diagnostics.size() >= 2 && failed.revision == 1);
    check(workbench.stage() == stage && workbench.selection() == SdfPathVector{object} && workbench.time() == 12);
    check(TfErrorMark().IsClean());

    // Another open replaces it, and requests based on the old stage are refused.
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.stage() != stage && workbench.revision() == 2);
    check(workbench.selection().empty() && workbench.time() == 0 && !workbench.playing());
    check_refused(workbench, {SelectPrims{{object}}, 1});
}

// The prim tree as text: one name for each row, indented by depth, with + or - before a collapsed or expanded branch,
// ! after an inactive prim and ? after one whose payload is not loaded. Leaves out the stage's root, which is always first.
std::string tree(const Workbench& workbench) {
    std::string result;
    for (const auto& row : workbench.prim_rows()->rows) {
        check((row.depth == 1) == row.path.IsAbsoluteRootPath() && (row.depth == 1) == result.empty());
        if (row.depth == 1) {
            result = "/";
            continue;
        }
        result += std::string(row.depth - 2, ' ') +
                  (!row.branch    ? ""
                   : row.expanded ? "-"
                                  : "+") +
                  row.path.GetName() + (row.active ? "" : "!") + (row.unloaded ? "?" : "") + "\n";
    }
    return result.empty() ? result : result.substr(1);
}

// A directory for stages that change on disk.
struct Files {
    Files()
        : directory(std::filesystem::temp_directory_path() /
                    ("kumi-usd-workbench-" + std::to_string(std::random_device{}()))) {
        std::filesystem::create_directory(directory);
    }
    ~Files() {
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
    }
    Files(const Files&) = delete;
    Files& operator=(const Files&) = delete;
    std::string path(const char* name) const { return (directory / name).generic_string(); }
    void write(const char* name, const std::string& text) const {
        std::ofstream(path(name), std::ios::binary) << "#usda 1.0\n" << text;
        // OpenUSD compares modification times in whole seconds on Windows.
        std::filesystem::last_write_time(path(name), time += std::chrono::seconds(2));
    }
    std::filesystem::path directory;
    mutable std::filesystem::file_time_type time = std::filesystem::file_time_type::clock::now();
};

void reopens() {
    const Files files;
    const SdfPath kept("/Root/Kept"), dropped("/Root/Dropped"), camera("/Camera");
    const std::string root = "def Camera \"Camera\" {}\ndef \"Root\" (references = @./part.usda@</Part>) {}\n";
    files.write("root.usda", root);
    files.write("part.usda", "def \"Part\" {\ndef Cube \"Kept\" {\ndouble size = 1\n}\n def \"Dropped\" {}\n}\n");
    Workbench workbench;
    check_refused(workbench, {ReopenStage{}});
    check_succeeds(workbench, {OpenStage{files.path("root.usda"), camera}});
    check_succeeds(workbench, {SelectPrims{{kept, dropped}}});
    check_succeeds(workbench, {SetTime{7}});
    check_succeeds(workbench, {SetPlaying{true}});
    const auto size = [&] {
        double value = 0;
        workbench.stage()->GetPrimAtPath(kept).GetAttribute(TfToken("size")).Get(&value);
        return value;
    };

    // Everything stays, except what is not on disk.
    const auto first = workbench.stage();
    first->SetEditTarget(first->GetSessionLayer());
    first->DefinePrim(SdfPath("/Unsaved"));
    check_succeeds(workbench, {ReopenStage{}});
    check(workbench.stage() != first && workbench.revision() == 3 &&
          !workbench.stage()->GetPrimAtPath(SdfPath("/Unsaved")));
    check(workbench.selection() == SdfPathVector{kept, dropped} && workbench.time() == 7 && workbench.playing());
    check(workbench.scene_camera() == camera && workbench.take_diagnostics().empty() && size() == 1);
    check(tree(workbench) == "Camera\n-Root\n Kept\n Dropped\n");

    // A layer that the root layer refers to has changed. The selection loses a prim, and says so.
    files.write("part.usda", "def \"Part\" {\ndef Cube \"Kept\" {\ndouble size = 25\n}\n def \"New\" {}\n}\n");
    check(size() == 1);
    check_succeeds(workbench, {ReopenStage{}});
    check(size() == 25 && workbench.selection() == SdfPathVector{kept} && workbench.take_diagnostics().size() == 1);
    check(tree(workbench) == "Camera\n-Root\n Kept\n New\n" && workbench.revision() == 4);
    workbench.settle();
    check(workbench.revision() == 4);

    // The free camera stays where it is, although a prim's camera is gone.
    files.write("root.usda", "def \"Root\" (references = @./part.usda@</Part>) {}\n");
    check_succeeds(workbench, {OrbitCamera{30, 10}});
    const auto view = workbench.camera().GetTransform();
    check_succeeds(workbench, {ReopenStage{}});
    check(workbench.scene_camera().IsEmpty() && workbench.camera().GetTransform() == view);
    check(tree(workbench) == "-Root\n Kept\n New\n");
    files.write("root.usda", root);
    check_succeeds(workbench, {OpenStage{files.path("root.usda"), camera}});
    files.write("root.usda", "def \"Root\" (references = @./part.usda@</Part>) {}\n");
    check_succeeds(workbench, {ReopenStage{}});
    check(workbench.scene_camera().IsEmpty() && workbench.take_diagnostics().size() == 1);

    // Opening the same path also reads the files again, but starts anew.
    files.write("part.usda", "def \"Part\" {\ndef Cube \"Kept\" {\ndouble size = 125\n}\n\n}\n");
    check_succeeds(workbench, {SelectPrims{{kept}}});
    check_succeeds(workbench, {OpenStage{files.path("root.usda")}});
    check(size() == 125 && workbench.selection().empty());

    // A layer that is gone gives a warning, one that is broken or missing at the root a failure without any change.
    std::filesystem::remove(files.path("part.usda"));
    auto result = workbench.execute({ReopenStage{}});
    check(result.outcome == Outcome::succeeded && !result.diagnostics.empty());
    for (const auto& diagnostic : result.diagnostics) check(diagnostic.severity == Diagnostic::Severity::warning);
    files.write("part.usda", "def \"Part\" {\ndef Cube \"Kept\" {\ndouble size = 5\n}\n\n}\n");
    check(workbench.execute({ReopenStage{}}).diagnostics.empty() && size() == 5);
    // Also one that only now is referred to, but was loaded before.
    const auto other = SdfLayer::FindOrOpen((files.write("other.usda", "def \"Part\" {}\n"), files.path("other.usda")));
    files.write("other.usda", "def \"Part\" {\ndef \"Late\" {}\n}\n");
    files.write("part.usda",
                "(\nsubLayers = [@./other.usda@]\n)\ndef \"Part\" {\ndef Cube \"Kept\" {\ndouble size = 5\n}\n}\n");
    check_succeeds(workbench, {ReopenStage{}});
    check(other && workbench.stage()->GetPrimAtPath(SdfPath("/Root/Late")) && size() == 5);
    check_succeeds(workbench, {SelectPrims{{kept}}});
    const auto stays = [&](const auto& command) {
        const auto stage = workbench.stage();
        const auto revision = workbench.revision();
        const auto failed = workbench.execute({command});
        check(failed.outcome == Outcome::failed && failed.diagnostics.size() >= 2 && failed.revision == revision);
        check(workbench.stage() == stage && workbench.selection() == SdfPathVector{kept} && size() == 5);
        check(TfErrorMark().IsClean());
    };
    files.write("root.usda", "def \"Root\" {");
    stays(ReopenStage{});
    stays(OpenStage{files.path("root.usda")});
    std::filesystem::remove(files.path("root.usda"));
    stays(ReopenStage{});
    files.write("root.usda", root);
    check_succeeds(workbench, {ReopenStage{}});
    check(size() == 5 && workbench.stage()->GetPrimAtPath(camera));

    // Without the plugin for a format, the rest of a stage opens, and a warning names the file. The file itself does not
    // open.
    files.write("cloud.unknown", "not for OpenUSD alone");
    stays(OpenStage{files.path("cloud.unknown")});
    files.write("root.usda", root + "def \"Cloud\" (references = @./cloud.unknown@) {}\n");
    result = workbench.execute({ReopenStage{}});
    check(result.outcome == Outcome::succeeded && result.diagnostics.size() == 1 && size() == 5);
    check(result.diagnostics[0].severity == Diagnostic::Severity::warning &&
          result.diagnostics[0].message.find("Cannot determine file format") != std::string::npos &&
          result.diagnostics[0].message.find("cloud.unknown") != std::string::npos);

    const auto extensions = kumiusd::usd::stage_extensions();
    check(extensions.size() >= 4 && extensions[0] == "usd" && extensions[1] == "usda");
}

void reloads_layers() {
    const Files files;
    const SdfPath kept("/Root/Kept"), dropped("/Root/Dropped"), session("/Session");
    const std::string root = "def \"Root\" (references = @./part.usda@</Part>) {}\n"
                             "def \"Late\" (references = @./late.usda@</Part>) {}\n";
    const auto part = [](const char* size, const char* more) {
        return "def \"Part\" {\ndef Cube \"Kept\" {\ndouble size = " + std::string(size) + "\n}\n" + more + "\n}\n";
    };
    files.write("root.usda", root);
    files.write("part.usda", part("1", "def \"Dropped\" {}"));
    Workbench workbench;
    check_refused(workbench, {ReloadLayers{}});
    check(workbench.execute({OpenStage{files.path("root.usda")}}).diagnostics.size() == 1); // late.usda is missing.
    check_succeeds(workbench, {SelectPrims{{kept, dropped}}});
    check_succeeds(workbench, {SetTime{7}});
    check_succeeds(workbench, {OrbitCamera{30, 10}});
    const auto stage = workbench.stage();
    const auto view = workbench.camera().GetTransform();
    const auto size = [&] {
        double value = 0;
        stage->GetPrimAtPath(kept).GetAttribute(TfToken("size")).Get(&value);
        return value;
    };

    // Nothing changed on disk, so nothing changes here.
    const auto revision = workbench.revision();
    const auto rows = workbench.prim_rows();
    check(workbench.execute({ReloadLayers{}}).diagnostics.size() == 1);
    check(workbench.revision() == revision && workbench.prim_rows() == rows);

    // The stage stays and follows the files, also one that was missing. Only edits in the session layer survive.
    stage->SetEditTarget(stage->GetSessionLayer());
    stage->DefinePrim(session);
    stage->SetEditTarget(stage->GetRootLayer());
    stage->DefinePrim(SdfPath("/Unsaved"));
    files.write("part.usda", part("25", "def \"New\" {}"));
    files.write("late.usda", "def \"Part\" {\ndef \"Found\" {}\n}\n");
    auto result = workbench.execute({ReloadLayers{}});
    check(result.outcome == Outcome::succeeded && result.diagnostics.empty() &&
          result.revision == workbench.revision());
    check(workbench.stage() == stage && size() == 25 && stage->GetPrimAtPath(session) &&
          !stage->GetPrimAtPath(SdfPath("/Unsaved")) && stage->GetPrimAtPath(SdfPath("/Late/Found")));
    check(workbench.selection() == SdfPathVector{kept} && workbench.take_diagnostics().size() == 1);
    check(workbench.time() == 7 && workbench.camera().GetTransform() == view);

    // What cannot be read keeps its content, also the root layer, and is told once.
    for (const auto* broken : {"part.usda", "root.usda"}) {
        files.write(broken, "def \"Part\" {");
        result = workbench.execute({ReloadLayers{}});
        check(result.outcome == Outcome::succeeded && !result.diagnostics.empty() && size() == 25);
        std::vector<std::string> messages;
        for (const auto& diagnostic : result.diagnostics) {
            check(diagnostic.severity == Diagnostic::Severity::warning);
            messages.push_back(diagnostic.message);
        }
        std::ranges::sort(messages);
        check(std::ranges::adjacent_find(messages) == messages.end());
        check(std::ranges::any_of(messages, [&](const auto& text) { return text.find(broken) != std::string::npos; }));
        check(TfErrorMark().IsClean());
    }
    std::filesystem::remove(files.path("part.usda"));
    files.write("root.usda", root);
    result = workbench.execute({ReloadLayers{}});
    check(result.outcome == Outcome::succeeded && !result.diagnostics.empty() && size() == 25);
    files.write("part.usda", part("5", ""));
    check(workbench.execute({ReloadLayers{}}).diagnostics.empty() && size() == 5);
}

void loads_payloads() {
    const Files files;
    const SdfPath set("/Set"), one("/Set/One"), two("/Set/Two"), inner("/Set/One/Inner"), deep("/Set/One/Inner/Deep");
    files.write("deep.usda", "def \"Part\" {\ndef Cube \"Deep\" {}\n}\n");
    files.write("part.usda", "def \"Part\" {\ndef \"Inner\" (payload = @./deep.usda@</Part>) {}\n}\n");
    files.write("root.usda", R"(def "Set" (kind = "group") {
    def "One" (payload = @./part.usda@</Part>) {}
    def "Two" (payload = @./part.usda@</Part>) {}
    def "Bad" (payload = @./missing.usda@</Part>) {}
    def "Off" (
        active = false
        payload = @./part.usda@</Part>
    ) {}
}
def "Plain" {
    def "Below" (payload = @./part.usda@</Part>) {}
}
)");
    Workbench workbench;
    check_refused(workbench, {LoadPrims{{set}}});
    check(!workbench.selection_loadable());
    // Without payloads, their files are not even looked for.
    auto result = workbench.execute({OpenStage{.path = files.path("root.usda"), .payloads = false}});
    check(result.outcome == Outcome::succeeded && result.diagnostics.empty() &&
          workbench.stage()->GetUsedLayers().size() == 2);
    check_succeeds(workbench, {ExpandPrim{set}});
    check(tree(workbench) == "-Set\n One?\n Two?\n Bad?\n Off!\n+Plain\n");
    check_succeeds(workbench, {SearchPrims{"one"}});
    check(tree(workbench) == "-Set\n One?\n");
    check_succeeds(workbench, {SearchPrims{""}});

    // One prim, with all payloads below it.
    const auto revision = workbench.revision();
    check_succeeds(workbench, {LoadPrims{{one}}});
    check(workbench.revision() == revision + 1 && workbench.stage()->GetPrimAtPath(deep) &&
          !workbench.stage()->GetPrimAtPath(two).IsLoaded());
    check(tree(workbench) == "-Set\n +One\n Two?\n Bad?\n Off!\n+Plain\n");
    // Again, it changes nothing.
    check_succeeds(workbench, {LoadPrims{{one}}});
    check(workbench.revision() == revision + 1);

    // Unloading drops what was selected in the payload, and says so.
    check_succeeds(workbench, {SelectPrims{{deep}}});
    check(!workbench.selection_loadable());
    check_succeeds(workbench, {LoadPrims{{inner}, false}});
    check(workbench.selection().empty() && workbench.take_diagnostics().size() == 1);
    check(tree(workbench) == "-Set\n -One\n  Inner?\n Two?\n Bad?\n Off!\n+Plain\n");

    // Reopening and reloading keep what is loaded.
    const auto loaded = tree(workbench);
    check_succeeds(workbench, {ReopenStage{}});
    check(tree(workbench) == loaded && workbench.execute({ReloadLayers{}}).diagnostics.empty() &&
          tree(workbench) == loaded);

    // A model group and the pseudo-root stand for all in them. What is wrong in a payload is told when it is loaded.
    result = workbench.execute({LoadPrims{{set}}});
    check(result.outcome == Outcome::succeeded && result.diagnostics.size() == 1 &&
          result.diagnostics[0].message.find("missing.usda") != std::string::npos);
    check(workbench.stage()->GetPrimAtPath(two.AppendChild(TfToken("Inner"))).IsLoaded() &&
          !workbench.stage()->GetPrimAtPath(SdfPath("/Plain/Below")).IsLoaded());
    check(workbench.execute({LoadPrims{{one}, false}}).diagnostics.empty()); // The other problem is not new.
    check_succeeds(workbench, {LoadPrims{{SdfPath::AbsoluteRootPath()}, false}});
    check(workbench.stage()->GetUsedLayers().size() == 2);
    check(workbench.execute({LoadPrims{{SdfPath::AbsoluteRootPath()}}}).diagnostics.size() == 1);
    check(workbench.stage()->GetPrimAtPath(SdfPath("/Plain/Below")).IsLoaded());

    // What is not loadable is refused, unless something else is.
    const SdfPath plain("/Plain"), off("/Set/Off");
    check_refused(workbench, {LoadPrims{}});
    check_refused(workbench, {LoadPrims{{plain, off}}});
    check_refused(workbench, {LoadPrims{{one, SdfPath("/Nothing")}}});
    check_succeeds(workbench, {LoadPrims{{plain, one}, false}});
    check(!workbench.stage()->GetPrimAtPath(one).IsLoaded() &&
          workbench.stage()->GetPrimAtPath(SdfPath("/Plain/Below")).IsLoaded());
    check_succeeds(workbench, {SelectPrims{{plain, off}}});
    check(!workbench.selection_loadable());
    check_succeeds(workbench, {SelectPrims{{plain, one}}});
    check(workbench.selection_loadable());
    check(TfErrorMark().IsClean());
}

void switches_variants() {
    const Files files;
    const SdfPath model("/Model"), one("/Model/One"), two("/Model/Two");
    const auto write = [&](const char* selection) {
        files.write("root.usda", R"(def "Model" (
    variants = {
        string shape = ")" + std::string(selection) +
                                     R"("
        string gone = "old"
    }
    prepend variantSets = ["shape", "size"]
) {
    variantSet "shape" = {
        "one" {
            def Cube "One" {}
        }
        "two" {
            def Cube "Two" {}
        }
        "broken" {
            def "Three" (references = @./missing.usda@) {}
        }
    }
    variantSet "size" = {
        "big" {}
    }
}
def "Source" {
    def "Inner" (prepend variantSets = "color") {
        variantSet "color" = {
            "red" {}
        }
    }
}
def "Instance" (
    instanceable = true
    references = </Source>
) {}
)");
    };
    write("one");
    Workbench workbench;
    check_refused(workbench, {SetVariant{model, "shape", "two"}});
    check_succeeds(workbench, {OpenStage{files.path("root.usda")}});
    const auto set = [&](std::size_t i) { return workbench.property_rows()->variant_sets.at(i); };
    check(workbench.property_rows()->variant_sets.empty());
    check_succeeds(workbench, {SelectPrims{{model}}});
    check(workbench.property_rows()->variant_sets.size() == 3 && !workbench.property_rows()->in_instance);
    check(set(0) == VariantSetRow{"shape", {"broken", "one", "two"}, "one"});
    check(set(1) == VariantSetRow{"size", {"big"}, ""});
    check(set(2) == VariantSetRow{"gone", {}, "old"}); // Selected, but the prim has no such set.

    // The edit goes to the session layer, and gives one revision.
    const auto stage = workbench.stage();
    const auto target = stage->GetEditTarget();
    auto revision = workbench.revision();
    check_succeeds(workbench, {SetVariant{model, "shape", "two"}});
    check(workbench.revision() == revision + 1 && stage->GetPrimAtPath(two) && !stage->GetPrimAtPath(one));
    check(set(0) == VariantSetRow{"shape", {"broken", "one", "two"}, "two", true});
    check(!stage->GetRootLayer()->IsDirty() && stage->GetEditTarget() == target);
    check(stage->GetSessionLayer()->GetPrimAtPath(model)->GetVariantSelections().count("shape") == 1);
    // The same again changes nothing.
    revision = workbench.revision();
    check_succeeds(workbench, {SetVariant{model, "shape", "two"}});
    check(workbench.revision() == revision);

    // What another variant does not have is no longer selected. Its problems are told, and only then.
    check_succeeds(workbench, {SelectPrims{{model, two}}});
    auto result = workbench.execute({SetVariant{model, "shape", "broken"}});
    check(result.outcome == Outcome::succeeded && result.diagnostics.size() == 1 &&
          result.diagnostics[0].message.find("missing.usda") != std::string::npos);
    check(workbench.selection() == SdfPathVector{model} && workbench.take_diagnostics().size() == 1);
    check(workbench.execute({SetVariant{model, "size", "big"}}).diagnostics.empty());

    // Reloading keeps the edit, over what the files now say. Without it, they decide again.
    write("two");
    check_succeeds(workbench, {ReloadLayers{}});
    check(set(0).selection == "broken" && set(0).in_session);
    check_succeeds(workbench, {SetVariant{model, "shape", ""}});
    check(set(0).selection == "two" && !set(0).in_session && set(1).in_session);
    check_succeeds(workbench, {SetVariant{model, "shape", "one"}});
    // Reopening drops it.
    check_succeeds(workbench, {ReopenStage{}});
    check(set(0).selection == "two" && !set(0).in_session && set(1).selection.empty());

    check_refused(workbench, {SetVariant{SdfPath("/Nothing"), "shape", "one"}});
    check_refused(workbench, {SetVariant{model, "nothing", "one"}});
    check_refused(workbench, {SetVariant{model, "gone", "old"}});
    check_refused(workbench, {SetVariant{model, "shape", "three"}});
    const SdfPath proxy("/Instance/Inner");
    check_refused(workbench, {SetVariant{proxy, "color", "red"}});
    check_refused(workbench, {SetVariant{workbench.stage()->GetPrototypes().at(0).GetPath(), "color", "red"}});
    check_succeeds(workbench, {SelectPrims{{proxy}}});
    check(workbench.property_rows()->in_instance && set(0) == VariantSetRow{"color", {"red"}, ""});

    // A selection that no variant matches is shown as it is.
    write("four");
    check_succeeds(workbench, {SelectPrims{{model}}});
    check_succeeds(workbench, {ReloadLayers{}});
    check(set(0).selection == "four" && set(0).variants.size() == 3);
    check(TfErrorMark().IsClean());
}

void masks_the_population() {
    const Files files;
    files.write("root.usda", R"(def "World" {
    def "One" {
        def "Child" {}
    }
    def "Two" {}
}
def "Other" {}
)");
    const auto path = files.path("root.usda");
    const SdfPath one("/World/One"), gone("/World/Gone");
    Workbench workbench;
    check_refused(workbench, {OpenStage{.path = path, .mask = {SdfPath("/World.size")}}});
    check_refused(workbench, {OpenStage{.path = path, .mask = {SdfPath("World")}}});
    check_succeeds(workbench, {OpenStage{.path = path, .mask = {one}}});
    check_succeeds(workbench, {SelectPrims{{SdfPath("/World/One/Child")}}});
    check(tree(workbench) == "-World\n -One\n  Child\n");
    check_succeeds(workbench, {ReopenStage{}});
    check(tree(workbench) == "-World\n -One\n  Child\n");

    // A prim that does not exist gives a warning. Another stage has no mask.
    const auto result = workbench.execute({OpenStage{.path = path, .mask = {one, gone}}});
    check(result.outcome == Outcome::succeeded && result.diagnostics.size() == 1 &&
          result.diagnostics[0].message.find(gone.GetString()) != std::string::npos);
    check(workbench.execute({OpenStage{.path = path, .camera = SdfPath("/Other"), .mask = {one}}}).outcome ==
          Outcome::failed);
    check_succeeds(workbench, {OpenStage{path}});
    check(tree(workbench) == "+World\nOther\n");
}

void reports_composition_errors() {
    const auto layer = SdfLayer::CreateAnonymous("broken.usda");
    check(layer->ImportFromString("#usda 1.0\ndef \"Broken\" (references = @./missing_reference.usda@) {}\n"));
    Workbench workbench;
    const auto result = workbench.execute({OpenStage{layer->GetIdentifier()}});
    check(result.outcome == Outcome::succeeded && result.diagnostics.size() == 1);
    check(result.diagnostics[0].severity == Diagnostic::Severity::warning &&
          result.diagnostics[0].message.find("missing_reference.usda") != std::string::npos);
}

void selects(const std::string& fixture) {
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    check_succeeds(workbench, {SelectPrims{{object, ground, object}}});
    check(workbench.selection() == SdfPathVector{object, ground} && workbench.revision() == 1);
    check_refused(workbench, {SelectPrims{{ground, SdfPath("/Nothing")}}});
    check_refused(workbench, {SelectPrims{{SdfPath("/World/Object.points")}}});
    check_refused(workbench, {SelectPrims{{SdfPath("World")}}});
    check_refused(workbench, {SelectPrims{{SdfPath()}}});
    check_succeeds(workbench, {SelectPrims{}});
    check(workbench.selection().empty());
}

// Two nested point instancers, a native instance that holds a point instancer, and models.
constexpr auto instances = R"(#usda 1.0
class "Shared" (
    kind = "component"
    assetInfo = {
        string name = "shared"
    }
    variants = {
        string look = "red"
    }
    prepend variantSets = "look"
) {
    def Mesh "Shape" (prepend apiSchemas = ["MaterialBindingAPI"])
    {
        point3f[] points = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
        float3[] extent = [(0, 0, 0), (1, 1, 0)]
        rel material:binding = </Paint>
        uniform token purpose = "proxy"
    }
    variantSet "look" = {
        "red" {}
    }
}
def Material "Paint" {}
def Xform "Group" (kind = "group")
{
    def "Model" (references = </Shared>) {}
}
def PointInstancer "Outer"
{
    rel prototypes = </Outer/Inner>
    int[] protoIndices = [0, 0, 0]
    point3f[] positions = [(0, 0, 0), (100, 0, 0), (200, 0, 0)]
    def PointInstancer "Inner"
    {
        rel prototypes = </Outer/Inner/Item>
        int[] protoIndices = [0, 0]
        point3f[] positions = [(0, 0, 0), (10, 0, 0)]
        def "Item" (references = </Shared>) {}
    }
}
class "Set"
{
    def PointInstancer "Dots"
    {
        rel prototypes = </Set/Dots/Dot>
        int[] protoIndices = [0]
        point3f[] positions = [(0, 0, 0)]
        def Cube "Dot" {}
    }
}
def Xform "Native" (
    instanceable = true
    references = </Set>
) {}
)";

void picks() {
    const auto layer = SdfLayer::CreateAnonymous("instances.usda");
    check(layer->ImportFromString(instances));
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto picked = [&](const Hit& hit) {
        std::string result;
        for (const auto mode : {PickMode::prims, PickMode::models, PickMode::instances, PickMode::prototypes}) {
            const auto found = pick(workbench.stage(), hit, mode);
            check(found.has_value());
            result += found->path.GetString() + (found->instance ? ":" + std::to_string(*found->instance) : "") + " ";
        }
        return result;
    };
    const SdfPath outer("/Outer"), inner("/Outer/Inner"), item("/Outer/Inner/Item/Shape"), shape("/Group/Model/Shape"),
        dots("/Native/Dots");
    const Hit nested{item, {{outer, 2}, {inner, 1}}};
    check(picked({shape, {}}) == "/Group/Model/Shape /Group/Model /Group/Model/Shape /Group/Model/Shape ");
    check(picked(nested) == "/Outer /Outer/Inner/Item /Outer:2 /Outer/Inner/Item/Shape:1 ");
    check(picked({SdfPath("/Native/Dots/Dot"), {{dots, 0}}}) == "/Native /Native/Dots/Dot /Native /Native/Dots/Dot:0 ");
    check(!pick(workbench.stage(), {SdfPath("/Gone"), {}}, PickMode::prims) &&
          !pick(workbench.stage(), {}, PickMode::models));

    // What is told about them.
    const auto told = [&](const Hit& hit) {
        std::string text;
        for (const auto& line : describe(workbench.stage(), hit, 0)) text += line + "\n";
        return text;
    };
    check(told({SdfPath("/Gone"), {}}).empty());
    check(told({shape, {}}) == "/Group/Model/Shape (Mesh)\nModel: /Group/Model\nPurpose: proxy\n"
                               "Single-sided, rightHanded\nPoints: 3, subdivision scheme: catmullClark\n"
                               "Material: /Paint\nAsset name: shared\nVariant look: red\n");
    check(told(nested).find("Instance 2 of 3 in /Outer\nInstance 1 of 2 in /Outer/Inner\n") != std::string::npos);
    const auto dot = told({SdfPath("/Native/Dots/Dot"), {{dots, 0}}});
    check(dot.find("No material\n") != std::string::npos &&
          dot.find("Native instance: /Native\n") != std::string::npos);

    // How a click changes the selection.
    const auto click = [&](const std::optional<Hit>& hit, PickGesture gesture) {
        if (auto command = workbench.select_picked(hit, gesture)) check_succeeds(workbench, {std::move(*command)});
        std::string result;
        for (const auto& path : workbench.selection()) {
            result += path.GetString();
            const auto found = workbench.selected_instances().find(path);
            if (found != workbench.selected_instances().end())
                for (const auto index : found->second) result += ":" + std::to_string(index);
            result += " ";
        }
        return result;
    };
    const auto of_outer = [&](int index) { return Hit{item, {{outer, index}, {inner, 0}}}; };
    using enum PickGesture;
    check(click(nested, replace) == "/Outer " && click(Hit{shape, {}}, add) == "/Outer /Group/Model/Shape ");
    check(click({}, add) == "/Outer /Group/Model/Shape " && click({}, toggle) == "/Outer /Group/Model/Shape ");
    check(click(nested, add) == "/Outer /Group/Model/Shape " && click(nested, toggle) == "/Group/Model/Shape ");
    check(click({}, replace).empty() && workbench.selection().empty());
    check_succeeds(workbench, {SetPickMode{PickMode::instances}});
    check(click(nested, replace) == "/Outer:2 " && click(of_outer(0), add) == "/Outer:0:2 ");
    check(click(of_outer(0), toggle) == "/Outer:2 " && click(of_outer(1), toggle) == "/Outer:1:2 ");
    check(click(of_outer(1), toggle) == "/Outer:2 " && click(nested, toggle).empty());
    // The whole prim and its instances take each other's place.
    check(click(nested, toggle) == "/Outer:2 ");
    check_succeeds(workbench, {SetPickMode{PickMode::prims}});
    check(click(nested, toggle) == "/Outer " && click(nested, toggle).empty() && click(nested, add) == "/Outer ");
    check_succeeds(workbench, {SetPickMode{PickMode::instances}});
    check(click(nested, toggle) == "/Outer:2 ");

    // Framing goes to the instance, and to nothing if the time or a change left it out.
    check_succeeds(workbench, {FrameSelection{}});
    check(workbench.view_height(1) < 20);
    check_refused(workbench, {SelectPrims{{outer}, {{inner, {0}}}}});
    check_refused(workbench, {SelectPrims{{outer}, {{outer, {-1}}}}});
    check_refused(workbench, {SelectPrims{{outer}, {{outer, {}}}}});
    check_succeeds(workbench, {SelectPrims{{outer}, {{outer, {7}}}}});
    check_refused(workbench, {FrameSelection{}});
    check_succeeds(workbench, {SelectPrims{{outer}}});
    check(workbench.selected_instances().empty());
    check_succeeds(workbench, {FrameSelection{}});
    check(workbench.view_height(1) > 100);

    // The instances leave the selection with their prim, and the modes stay when another stage opens.
    check(click(nested, replace) == "/Outer:2 ");
    check_succeeds(workbench, {ShowPrimInfo{true}});
    check_succeeds(workbench, {ReopenStage{}});
    check(workbench.selected_instances().size() == 1);
    workbench.stage()->SetEditTarget(workbench.stage()->GetSessionLayer());
    check(workbench.stage()->GetPrimAtPath(outer).SetActive(false));
    workbench.settle();
    check(workbench.selection().size() == 1);
    check_succeeds(workbench, {ShowPrimKinds{{.inactive = false}}});
    check(workbench.selection().empty() && workbench.selected_instances().empty());
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check(workbench.pick_mode() == PickMode::instances && workbench.prim_info());
}

void follows_changes(const std::string& fixture) {
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    check_succeeds(workbench, {SelectPrims{{object, ground}}});
    const auto stage = workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());

    // One revision for a batch, and none without a change.
    check(stage->GetPrimAtPath(ground).SetMetadata(TfToken("comment"), std::string("one")));
    check(stage->GetPrimAtPath(ground).SetMetadata(TfToken("comment"), std::string("two")));
    check(workbench.revision() == 1);
    workbench.settle();
    workbench.settle();
    check(workbench.revision() == 2 && workbench.selection().size() == 2 && workbench.take_diagnostics().empty());

    // A change that is not settled yet already makes a request stale.
    stage->DefinePrim(SdfPath("/World/Added"));
    const auto stale = workbench.execute({SelectPrims{}, 2});
    check(stale.outcome == Outcome::refused && stale.revision == 3 && workbench.selection().size() == 2);
    check_succeeds(workbench, {SelectPrims{{ground, SdfPath("/World/Added")}}, 3});

    // A prim that disappears leaves the selection, which is reported once.
    check(stage->RemovePrim(SdfPath("/World/Added")));
    workbench.settle();
    check(workbench.revision() == 4 && workbench.selection() == SdfPathVector{ground});
    const auto diagnostics = workbench.take_diagnostics();
    check(diagnostics.size() == 1 && diagnostics[0].message.find("/World/Added") != std::string::npos);
    check(workbench.take_diagnostics().empty());

    // The replaced stage no longer counts.
    check_succeeds(workbench, {OpenStage{fixture}});
    stage->DefinePrim(SdfPath("/World/Late"));
    workbench.settle();
    check(workbench.revision() == 5);
}

// The further columns of the prim tree, and the edits that they offer.
void shows_and_edits_visibility() {
    const auto layer = SdfLayer::CreateAnonymous("visibility.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Source" {
    def Cube "Part" {}
}
def Xform "Set" (kind = "assembly"; prepend apiSchemas = ["GeomModelAPI"]) {
    uniform token model:drawMode = "cards"
    def Xform "Model" (kind = "component") {
        def Cube "Blinks" {
            token visibility.timeSamples = { 0: "inherited", 10: "invisible" }
            def Cube "Below" {}
        }
        def Camera "Eye" {}
        def Material "Look" {}
    }
}
def Xform "Plain" (kind = "component") {}
def Xform "Instance" (instanceable = true; references = </Source>) {}
def Cube "Off" (active = false) {}
)"));
    Workbench workbench;
    const SdfPath set("/Set"), model("/Set/Model"), blinks("/Set/Model/Blinks"), below("/Set/Model/Blinks/Below"),
        eye("/Set/Model/Eye"), look("/Set/Model/Look"), proxy("/Instance/Part"), off("/Off");
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check_succeeds(workbench, {SelectPrims{{below, proxy}}});
    const auto stage = workbench.stage();
    const auto row = [&](const SdfPath& path) {
        return *std::ranges::find(workbench.prim_rows()->rows, path, &PrimRow::path);
    };
    const auto shown = [&](const SdfPath& path) { return row(path).visibility; };
    using enum Shown;
    check(shown(set) == visible && shown(blinks) == visible && shown(look) == no_say && shown(off) == no_say);
    check(shown(SdfPath::AbsoluteRootPath()) == no_say && shown(proxy) == visible && row(proxy).in_instance);
    check(row(eye).guides == invisible && row(set).guides == no_say);
    check(row(set).draw_mode == "cards" && !row(set).draw_mode_inherited);
    check(row(model).draw_mode == "cards" && row(model).draw_mode_inherited && row(blinks).draw_mode.empty());
    check(row(SdfPath("/Plain")).draw_mode == "default" && !row(SdfPath("/Plain")).draw_mode_inherited);

    // The rows follow the time, and stay the same objects while nothing differs.
    auto rows = workbench.prim_rows();
    check_succeeds(workbench, {SetTime{5}});
    check(workbench.prim_rows() == rows && rows->animated);
    check_succeeds(workbench, {SetTime{10}});
    check(workbench.prim_rows() != rows && shown(blinks) == invisible && !row(blinks).hidden_above);
    check(shown(below) == visible && row(below).hidden_above && !row(eye).hidden_above);
    check(*workbench.prim_rows() ==
          read_prim_rows(stage, {.expanded = {SdfPath::AbsoluteRootPath(), set, model, blinks, SdfPath("/Instance")}},
                         10, 0));

    // Time codes of the session can place the files' values at other times.
    stage->GetSessionLayer()->SetTimeCodesPerSecond(48);
    workbench.settle();
    check(shown(blinks) == visible);
    stage->GetSessionLayer()->ClearTimeCodesPerSecond();
    workbench.settle();
    check(shown(blinks) == invisible);

    // The session goes before the files, at every time, until its opinion is removed.
    const auto of = [&](Visibility visibility, const SdfPathVector& paths) {
        check_succeeds(workbench, {SetVisibility{paths, visibility}});
    };
    check_succeeds(workbench, {SelectPrims{{blinks}}});
    check(!workbench.selection_has_session_visibility());
    of(Visibility::inherited, {blinks});
    check(shown(blinks) == visible && !row(below).hidden_above && workbench.selection_has_session_visibility());
    check_succeeds(workbench, {SetTime{0}});
    of(Visibility::from_files, {blinks});
    check(!workbench.selection_has_session_visibility() && workbench.prim_rows()->animated);
    check_succeeds(workbench, {SetTime{10}});
    check(shown(blinks) == invisible);

    // Several at once are one revision. Those without a say are left out.
    const auto revision = workbench.revision();
    of(Visibility::invisible, {set, eye, look, proxy, off});
    check(workbench.revision() == revision + 1 && shown(set) == invisible && shown(eye) == invisible);
    check(row(model).hidden_above && shown(model) == visible && shown(proxy) == visible);
    check(!stage->GetSessionLayer()->GetPrimAtPath(look) && !stage->GetSessionLayer()->GetPrimAtPath(off));
    of(Visibility::invisible, {set, eye}); // The same again.
    check(workbench.revision() == revision + 1);
    check_refused(workbench, {SetVisibility{{look, proxy, off}}});
    check_refused(workbench, {SetVisibility{{set, SdfPath("/Nothing")}}});
    check_refused(workbench, {SetVisibility{}});

    check_succeeds(workbench, {ShowGuides{{eye, set}}});
    check(row(eye).guides == visible && row(set).guides == no_say);
    check_succeeds(workbench, {ShowGuides{{eye}, false}});
    check(row(eye).guides == invisible);
    check_refused(workbench, {ShowGuides{{set, proxy}}});

    // A search shows the ancestors, and what they hide.
    check_succeeds(workbench, {SearchPrims{"Below"}});
    check(workbench.prim_rows()->rows.size() == 5 && row(below).hidden_above);
    check(!layer->IsDirty() || layer->IsAnonymous());
    check(!layer->GetAttributeAtPath(set.AppendProperty(TfToken("visibility"))));
}

// Shows prims that others hide, or only some, and resets all of it.
void shows_only_some_prims() {
    const auto layer = SdfLayer::CreateAnonymous("hidden.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Source" {
    def Cube "Part" {}
}
def Xform "Set" {
    token visibility.timeSamples = { 0: "inherited", 10: "invisible" }
    def Xform "Model" {
        def Cube "A" {}
        def Cube "B" {
            token visibility = "invisible"
        }
    }
    def Xform "Other" {
        def Cube "C" {}
    }
    def Material "Look" {}
}
def Cube "Alone" {}
def Xform "Instance" (instanceable = true; references = </Source>) {}
def Cube "Off" (active = false) {}
class Cube "Class" {}
)"));
    Workbench workbench;
    check_refused(workbench, {ResetVisibility{}}); // Without a stage.
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto stage = workbench.stage();
    const SdfPath set("/Set"), a("/Set/Model/A"), b("/Set/Model/B"), c("/Set/Other/C"), alone("/Alone"),
        part("/Source/Part"), look("/Set/Look"), proxy("/Instance/Part");
    // The prims that are drawn at the current time.
    const auto drawn = [&] {
        SdfPathVector result;
        for (const auto& path : {part, a, b, c, alone, proxy})
            if (UsdGeomImageable(stage->GetPrimAtPath(path)).ComputeVisibility(workbench.time()) !=
                UsdGeomTokens->invisible)
                result.push_back(path);
        return result;
    };
    const auto session = [&](const char* path) {
        return bool(stage->GetSessionLayer()->GetAttributeAtPath(SdfPath(path).AppendProperty(TfToken("visibility"))));
    };
    using Paths = SdfPathVector;
    const Paths at_first{part, a, c, alone, proxy};
    check(drawn() == at_first);

    // Nothing above hides it, so only the prim itself changes.
    auto revision = workbench.revision();
    check_succeeds(workbench, {SetVisibility{{b}, Visibility::visible}});
    check(drawn() == Paths{part, a, b, c, alone, proxy} && workbench.revision() == revision + 1);
    check(session("/Set/Model/B") && !session("/Set") && !session("/Set/Model/A"));
    check_succeeds(workbench, {ResetVisibility{}});
    check(drawn() == at_first && !session("/Set/Model/B"));

    // An animated ancestor hides it at this time. What else that one hid stays hidden.
    check_succeeds(workbench, {SetTime{10}});
    check(drawn() == Paths{part, alone, proxy});
    check_succeeds(workbench, {SetVisibility{{a}, Visibility::inherited}});
    check(drawn() == Paths{part, alone, proxy});
    revision = workbench.revision();
    check_succeeds(workbench, {SetVisibility{{a}, Visibility::visible}});
    check(drawn() == Paths{part, a, alone, proxy} && workbench.revision() == revision + 1);
    check(session("/Set/Other") && !session("/Set/Look"));
    check_succeeds(workbench, {SetVisibility{{c, b}, Visibility::visible}});
    check(drawn() == Paths{part, a, b, c, alone, proxy});

    // Only some, whatever the session said before.
    revision = workbench.revision();
    check_succeeds(workbench, {SetVisibility{{a, look, proxy}, Visibility::only}});
    check(drawn() == Paths{a} && workbench.revision() == revision + 1);
    check(!session("/Off") && !session("/Class"));
    check_succeeds(workbench, {SetTime{0}});
    check(drawn() == Paths{a});
    check_succeeds(workbench, {SetVisibility{{c, alone}, Visibility::only}});
    check(drawn() == Paths{c, alone});
    check_succeeds(workbench, {SetVisibility{{a, set}, Visibility::only}}); // One is in the other.
    check(drawn() == Paths{a, c});
    check_succeeds(workbench, {SetVisibility{{SdfPath("/Instance")}, Visibility::only}});
    check(drawn() == Paths{proxy});

    // A refused request keeps what was visible.
    for (const auto& paths : {Paths{}, Paths{look}, Paths{proxy}, Paths{SdfPath("/Off")}, Paths{a, SdfPath("/None")}})
        check_refused(workbench, {SetVisibility{paths, Visibility::only}});
    check(drawn() == Paths{proxy});
    for (const auto& paths : {Paths{}, Paths{look, proxy}, Paths{SdfPath::AbsoluteRootPath()}}) {
        check_succeeds(workbench, {SelectPrims{paths}});
        check(!workbench.selection_has_visibility());
    }
    check_succeeds(workbench, {SelectPrims{{look, a}}});
    check(workbench.selection_has_visibility());

    // Resetting leaves other edits, and changes nothing where there is nothing to reset.
    const SdfPath kept("/Alone.size");
    SdfCreatePrimAttributeInLayer(stage->GetSessionLayer(), kept, SdfValueTypeNames->Double);
    check_succeeds(workbench, {ResetVisibility{}});
    check(drawn() == at_first && stage->GetSessionLayer()->GetAttributeAtPath(kept));
    revision = workbench.revision();
    check_succeeds(workbench, {ResetVisibility{}});
    check(workbench.revision() == revision && !layer->IsEmpty());
}

void activates_prims() {
    const auto layer = SdfLayer::CreateAnonymous("active.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Source" {
    def Cube "Part" {}
}
def Xform "Set" {
    def Camera "Eye" {}
    def Cube "A" {}
}
def Cube "Other" {}
def Cube "Off" (active = false) {}
def Xform "Instance" (instanceable = true; references = </Source>) {}
)"));
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto stage = workbench.stage();
    const SdfPath set("/Set"), a("/Set/A"), other("/Other"), off("/Off"), instance("/Instance"),
        proxy("/Instance/Part");
    const auto active = [&](const SdfPath& path) { return stage->GetPrimAtPath(path).IsActive(); };
    const auto can = [&](const SdfPathVector& paths) {
        check_succeeds(workbench, {SelectPrims{paths}});
        return std::pair(workbench.selection_can_become(true), workbench.selection_can_become(false));
    };
    check(can({}) == std::pair(false, false) && can({SdfPath::AbsoluteRootPath(), proxy}) == std::pair(false, false));
    check(can({a}) == std::pair(false, true) && can({off}) == std::pair(true, false));
    check(can({a, off}) == std::pair(true, true));

    // A prim and one below it at once. Both leave the selection, which is no news, but others stay in it.
    check_succeeds(workbench, {UseCamera{SdfPath("/Set/Eye")}});
    check_succeeds(workbench, {SelectPrims{{a, set, other}}});
    auto revision = workbench.revision();
    check_succeeds(workbench, {ActivatePrims{{a, set, proxy}, false}});
    check(workbench.revision() == revision + 1 && !active(set) && !stage->GetPrimAtPath(a));
    check(workbench.selection() == SdfPathVector{other} && workbench.scene_camera().IsEmpty());
    const auto diagnostics = workbench.take_diagnostics();
    check(diagnostics.size() == 1 && diagnostics[0].message.find("/Set/Eye") != std::string::npos);
    check(!std::ranges::find(workbench.prim_rows()->rows, set, &PrimRow::path)->active);

    // The prim below kept its own opinion.
    check_succeeds(workbench, {SelectPrims{{set}}});
    check_succeeds(workbench, {ActivatePrims{{set}}});
    check(active(set) && !active(a) && workbench.selection() == SdfPathVector{set});
    check_succeeds(workbench, {ActivatePrims{{a, off}}});
    check(active(a) && active(off));
    revision = workbench.revision();
    check_succeeds(workbench, {ActivatePrims{{a, off}}}); // The same again.
    check(workbench.revision() == revision);

    // An instance as a whole, but nothing in it.
    check_refused(workbench, {ActivatePrims{{proxy}, false}});
    check_refused(workbench, {ActivatePrims{{SdfPath::AbsoluteRootPath()}, false}});
    check_refused(workbench, {ActivatePrims{{other, SdfPath("/None")}, false}});
    check_refused(workbench, {ActivatePrims{}});
    check_succeeds(workbench, {ActivatePrims{{instance}, false}});
    check(!active(instance) && active(SdfPath("/Source")));
    check(!layer->GetPrimAtPath(off)->GetActive() && layer->GetPrimAtPath(set)->GetActive()); // The files' layer.
}

void changes_draw_modes() {
    const auto layer = SdfLayer::CreateAnonymous("modes.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Set" (kind = "assembly") {
    def Xform "Model" (kind = "component") {
        def Cube "Shape" {}
    }
    def Xform "Own" (kind = "component"; prepend apiSchemas = ["GeomModelAPI"]) {
        uniform token model:drawMode = "origin"
    }
}
def Xform "Instance" (kind = "component"; instanceable = true; references = </Set/Model>) {}
def Xform "Off" (kind = "component"; active = false) {}
)"));
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check_succeeds(workbench, {ExpandPrim{SdfPath("/Set")}});
    const auto stage = workbench.stage();
    const SdfPath set("/Set"), model("/Set/Model"), own("/Set/Own"), shape("/Set/Model/Shape"), instance("/Instance");
    const auto row = [&](const SdfPath& path) {
        return *std::ranges::find(workbench.prim_rows()->rows, path, &PrimRow::path);
    };
    const auto choose = [&](const SdfPathVector& paths, ModelDrawMode mode) {
        check_succeeds(workbench, {SetDrawMode{paths, mode}});
    };
    using enum ModelDrawMode;
    check(row(own).draw_mode == "origin" && !row(own).draw_mode_edited);
    const auto revision = workbench.revision();
    choose({set, shape}, cards); // Only one is a model.
    check(workbench.revision() == revision + 1 && row(set).draw_mode == "cards" && row(set).draw_mode_edited);
    check(row(model).draw_mode == "cards" && row(model).draw_mode_inherited && !row(model).draw_mode_edited);
    check(row(own).draw_mode == "origin" && !stage->GetSessionLayer()->GetPrimAtPath(shape));
    choose({model}, cards); // It is so already.
    check(workbench.revision() == revision + 1);
    choose({model, own, instance}, bounds);
    for (const auto& path : {model, own, instance})
        check(row(path).draw_mode == "bounds" && row(path).draw_mode_edited);
    choose({model}, standard); // Over the ancestor's.
    check(row(model).draw_mode == "default" && !row(model).draw_mode_inherited);

    choose({model, own}, from_files);
    check(row(model).draw_mode == "cards" && row(own).draw_mode == "origin" && !row(own).draw_mode_edited);
    choose({set, instance}, from_files);
    check(row(model).draw_mode == "default" && row(instance).draw_mode == "default");
    choose({set}, from_files); // There is nothing to remove.

    check_refused(workbench, {SetDrawMode{{shape, SdfPath("/Off"), SdfPath("/Instance/Shape")}, cards}});
    check_refused(workbench, {SetDrawMode{{SdfPath::AbsoluteRootPath()}, cards}});
    check_refused(workbench, {SetDrawMode{{set, SdfPath("/None")}, cards}});
    check_refused(workbench, {SetDrawMode{}});
}

void uses_display_names() {
    const auto layer = SdfLayer::CreateAnonymous("names.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Named" (displayName = "Left Door") {
    def Cube "Plain" {}
}
def Cube "Off" (
    active = false
    displayName = "Two\nlines"
) {}
def Xform "Instance" (
    instanceable = true
    references = </Named>
) {}
)"));
    Workbench workbench;
    check_refused(workbench, {UseDisplayNames{false}}); // Without a stage.
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto names = [&] {
        std::string result;
        for (const auto& row : workbench.prim_rows()->rows) result += row.path.GetName() + "=" + row.display_name + ";";
        return result;
    };
    const auto search = [&](const char* text) {
        check_succeeds(workbench, {SearchPrims{text}});
        return workbench.prim_rows()->matches;
    };
    check(workbench.uses_display_names());
    check(names() == "/=;Named=Left Door;Off=Two lines;Instance=Left Door;");
    // A search goes by what is shown.
    check(search("left d") == 2 && search("named") == 0 && search("plain") == 2);
    check_succeeds(workbench, {UseDisplayNames{false}});
    check(search("left d") == 0 && search("named") == 1 && search("plain") == 2 && search("") == 0);
    check(names() == "/=;Named=;Off=;Instance=;");
    // Then a changed one makes no difference, but once they are used again it does.
    auto rows = workbench.prim_rows();
    workbench.stage()->GetPrimAtPath(SdfPath("/Named")).SetDisplayName("Right Door");
    workbench.settle();
    check(workbench.prim_rows() == rows);
    // Another stage is shown the same way.
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check(!workbench.uses_display_names());
    check_succeeds(workbench, {UseDisplayNames{true}});
    rows = workbench.prim_rows();
    check_succeeds(workbench, {UseDisplayNames{true}});
    check(workbench.prim_rows() == rows);
    workbench.stage()->GetPrimAtPath(SdfPath("/Named")).SetDisplayName("Back Door");
    workbench.settle();
    check(names().find("Named=Back Door;") != std::string::npos);
    workbench.stage()->GetPrimAtPath(SdfPath("/Named")).SetDisplayName("");
    workbench.settle();
    check(names().find("Named=;") != std::string::npos);
}

void expands_to_a_depth() {
    const auto layer = SdfLayer::CreateAnonymous("deep.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "A" {
    def Xform "B" {
        def Xform "C" {
            def Cube "Leaf" {}
        }
    }
    over "Over" {
        def Cube "In" {}
    }
}
def Xform "Instance" (instanceable = true; references = </A/B>) {}
)"));
    Workbench workbench;
    check_refused(workbench, {ExpandToDepth{}}); // Without a stage.
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto names = [&] {
        std::string result;
        for (const auto& row : workbench.prim_rows()->rows)
            if (!row.path.IsAbsoluteRootPath()) result += row.path.GetName() + " ";
        return result;
    };
    const auto expand = [&](int depth) {
        check_succeeds(workbench, {ExpandToDepth{depth}});
        return names();
    };
    check(names() == "A Instance ");
    check(expand(2) == "A B Instance C ");
    check(expand(3) == "A B C Instance C Leaf ");
    const auto all = expand(ExpandToDepth::all);
    check(all == "A B C Leaf Instance C Leaf " && expand(4) == all);
    const auto rows = workbench.prim_rows();
    check(expand(100) == all && workbench.prim_rows() == rows);
    check(expand(1) == "A Instance "); // Deeper ones are collapsed, and do not come back with their parent.
    check_succeeds(workbench, {ExpandPrim{SdfPath("/A")}});
    check(names() == "A B Instance ");
    check(expand(0).empty() && workbench.prim_rows()->rows.size() == 1);
    check_refused(workbench, {ExpandToDepth{-1}});

    // The kinds that are shown count.
    check_succeeds(workbench, {ShowPrimKinds{{.prototypes = true, .undefined = true}}});
    const auto prototype = workbench.stage()->GetPrototypes().front().GetName().GetString() + " ";
    check(expand(ExpandToDepth::all) == "A B C Leaf Over In Instance C Leaf " + prototype + "C Leaf ");
    check(expand(1) == "A Instance " + prototype);
    check_succeeds(workbench, {ShowPrimKinds{}});

    // A search has its own.
    check_succeeds(workbench, {SearchPrims{"leaf"}});
    check(names() == "A B C Leaf Instance C Leaf " && expand(2) == "A B Instance C ");
    check(expand(ExpandToDepth::all) == "A B C Leaf Instance C Leaf ");
    check_succeeds(workbench, {SearchPrims{}});
    check(names() == "A Instance ");

    // Few prims whose instances hold too many rows: 110 * 110 * 110.
    const auto many = SdfLayer::CreateAnonymous("many.usda");
    for (int level = 0; level < 3; ++level) {
        const SdfPath source("/Level" + std::to_string(level));
        SdfCreatePrimInLayer(many, source)->SetSpecifier(SdfSpecifierClass);
        for (int i = 0; i < 110; ++i) {
            const auto prim = SdfCreatePrimInLayer(many, source.AppendChild(TfToken("P" + std::to_string(i))));
            prim->SetSpecifier(SdfSpecifierDef);
            if (level == 0) continue;
            prim->SetInstanceable(true);
            prim->GetReferenceList().Prepend(SdfReference({}, SdfPath("/Level" + std::to_string(level - 1))));
        }
    }
    const auto top = SdfCreatePrimInLayer(many, SdfPath("/Top"));
    top->SetSpecifier(SdfSpecifierDef);
    top->GetReferenceList().Prepend(SdfReference({}, SdfPath("/Level2")));
    check_succeeds(workbench, {OpenStage{many->GetIdentifier()}});
    check_refused(workbench, {ExpandToDepth{ExpandToDepth::all}});
    check_succeeds(workbench, {ExpandToDepth{3}});
    check(workbench.prim_rows()->rows.size() == 1 + 1 + 110 + 110 * 110);
}

// A change makes the workbench read again only what it can affect.
void keeps_what_did_not_change(const std::string& fixture) {
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    check_succeeds(workbench, {SelectPrims{{object}}});
    const auto stage = workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    const auto change = [&](const std::function<void()>& edit) {
        const auto rows = workbench.prim_rows();
        const auto properties = workbench.property_rows();
        const auto* bounds = &workbench.stage_bounds();
        const auto before = *bounds;
        const auto revision = workbench.revision();
        edit();
        workbench.settle();
        check(workbench.revision() == revision + 1);
        const auto& after = workbench.stage_bounds();
        return std::array{workbench.prim_rows() != rows, workbench.property_rows() != properties,
                          after.center != before.center || after.radius != before.radius};
    };
    using Changed = std::array<bool, 3>; // The prim rows, the property rows and the bounds.
    const auto attribute = [&](const SdfPath& prim, const char* name) {
        return stage->GetPrimAtPath(prim).GetAttribute(TfToken(name));
    };
    const SdfPath added("/World/Added"), below("/World/Materials/Added");
    const auto own = [&] { attribute(object, "doubleSided").Set(true); };
    const auto other = [&] { attribute(ground, "doubleSided").Set(true); };
    check(change(own) == Changed{false, true, false} && change(other) == Changed{false, false, false});
    // The first value created the opinion; this one only changes it.
    check(change([&] { attribute(object, "doubleSided").Set(false); }) == Changed{false, true, false});
    check(change([&] { attribute(ground, "extent").Set(VtVec3fArray{{-9, -9, 0}, {9, 9, 0}}); }) ==
          Changed{false, false, true});
    check(change([&] { attribute(object, "visibility").Set(TfToken("invisible")); }) == Changed{true, true, false});
    check(change([&] { stage->SetEndTimeCode(50); }) == Changed{false, false, false});
    // Prims that come and go, below a prim with shown children and below one with hidden ones.
    check(change([&] { stage->DefinePrim(added, TfToken("Scope")); }) == Changed{true, false, false});
    check(change([&] { stage->DefinePrim(below); }) == Changed{false, false, false});
    check(change([&] { stage->RemovePrim(added); }) == Changed{true, false, false});
    check(change([&] { stage->GetPrimAtPath(ground).SetActive(false); }) == Changed{true, false, true});
    check(change([&] { stage->GetPrimAtPath(SdfPath("/World")).SetMetadata(TfToken("kind"), TfToken("group")); }) ==
          Changed{true, true, false}); // It has a draw mode now.
    // Another stage is another one, also with the same prims.
    const auto rows = workbench.prim_rows();
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.prim_rows() != rows);
}

// After any edits, the workbench has what reading everything again gives.
void agrees_with_a_new_reading() {
    const auto layer = SdfLayer::CreateAnonymous("edited.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Source"
{
    def Cube "Shape" { }
    def Xform "Inner"
    {
        def Cube "Deep" { }
        def Camera "Eye" { }
    }
}
def Xform "One" (
    instanceable = true
    references = </Source>
)
{
}
def Xform "Two" (
    instanceable = true
    references = </Source>
)
{
}
def Xform "Plain" (
    variants = {
        string size = "small"
    }
    prepend variantSets = "size"
)
{
    variantSet "size" = {
        "small" {
            def Cube "Part"
            {
                double size = 1
            }
        }
        "large" {
            def Cube "Part"
            {
                double size = 40
            }
            def Cube "More" { }
        }
    }
    def Cube "Cube"
    {
        rel friend = </Source>
    }
    def Scope "Empty" { }
}
def Xform "Three" (
    instanceable = true
    payload = </Source>
)
{
}
def Xform "Four" (
    instanceable = true
    payload = </Source>
)
{
}
def Material "Look"
{
    def Shader "Surface"
    {
        float inputs:ior = 1
    }
}
)"));
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto stage = workbench.stage();
    const std::vector<const char*> paths{"/Source",
                                         "/Source/Shape",
                                         "/Source/Inner",
                                         "/Source/Inner/Deep",
                                         "/One",
                                         "/One/Shape",
                                         "/Three",
                                         "/Three/Inner",
                                         "/Three/Inner/Deep",
                                         "/Four",
                                         "/Four/Shape",
                                         "/One/Inner",
                                         "/One/Inner/Deep",
                                         "/Two",
                                         "/Two/Shape",
                                         "/Plain",
                                         "/Plain/Part",
                                         "/Plain/More",
                                         "/Plain/Cube",
                                         "/Plain/Empty",
                                         "/Plain/New",
                                         "/Look",
                                         "/Look/Surface"};
    std::mt19937 random(7);
    const auto pick = [&](std::size_t count) { return std::size_t(random() % count); };
    SdfPathSet expanded{SdfPath::AbsoluteRootPath()};
    std::string search;
    PrimKinds kinds;
    bool display_names = true;
    int compared = 0, properties_compared = 0;
    for (int i = 0; i < 1500; ++i) {
        // Several edits can be settled at once.
        for (auto edits = 1 + pick(3); edits > 0; --edits) {
            const SdfPath path(paths[pick(paths.size())]);
            auto prim = stage->GetPrimAtPath(path);
            const auto action = pick(16);
            if (action == 0 && path.GetName() == "New") {
                const auto parent = stage->GetPrimAtPath(path.GetParentPath());
                if (!parent.IsActive() || parent.IsInstance()) continue;
                if (pick(2))
                    UsdGeomCube::Define(stage, path);
                else
                    UsdGeomCamera::Define(stage, path);
                continue;
            }
            if (!prim || prim.IsInstanceProxy()) continue;
            const double number = double(1 + pick(20));
            // Without an effect on the scene, but not on how it is composed.
            if (action == 13) SdfCreatePrimInLayer(stage->GetSessionLayer(), path);
            if (action == 13 && pick(4) == 0) stage->OverridePrim(SdfPath("/Over"));
            if (action == 13 && pick(4) == 0) stage->RemovePrim(SdfPath("/Over"));
            if (action == 13 && pick(4) == 0) stage->CreateClassPrim(SdfPath("/Class"));
            if (action == 13 && pick(4) == 0) stage->RemovePrim(SdfPath("/Class"));
            if (action == 14 && pick(4) == 0) stage->SetEndTimeCode(number);
            if (action == 14) stage->GetSessionLayer()->SetTimeCodesPerSecond(number);
            if (action == 15)
                if (const auto spec = SdfCreatePrimInLayer(stage->GetSessionLayer(), path))
                    spec->SetCustomData("note", VtValue(number));
            if (action == 12 && prim.IsActive() && prim.HasAuthoredPayloads()) {
                if (pick(2))
                    stage->Load(path);
                else
                    stage->Unload(path);
            }
            if (action == 1) prim.SetActive(pick(3) > 0);
            if (action == 2)
                if (const UsdGeomCube cube{prim}) cube.GetSizeAttr().Set(number);
            if (action == 3)
                if (const UsdGeomXform xform{prim}) {
                    bool reset = false;
                    const auto ops = xform.GetOrderedXformOps(&reset);
                    (ops.empty() ? xform.AddTranslateOp() : ops.front()).Set(GfVec3d(number, 0, -number));
                }
            if (action == 4 && path.GetName() == "Plain") switch (pick(3)) {
                    case 0:
                        prim.GetVariantSet("size").SetVariantSelection("small");
                        break;
                    case 1:
                        prim.GetVariantSet("size").SetVariantSelection("large");
                        break;
                    default:
                        check_succeeds(workbench, {SetVariant{path, "size", pick(2) ? "large" : ""}});
                }
            if (action == 5)
                if (const UsdGeomImageable shown{prim})
                    shown.GetVisibilityAttr().Set(TfToken(pick(2) ? "inherited" : "invisible"));
            if (action == 5 && pick(4) == 0)
                prim.SetMetadata(TfToken("kind"), TfToken(pick(2) ? "group" : "component"));
            if (action == 5 && prim.IsModel())
                prim.CreateAttribute(TfToken("model:drawMode"), SdfValueTypeNames->Token, false, SdfVariabilityUniform)
                    .Set(TfToken(pick(2) ? "cards" : "inherited"));
            if (action == 6) prim.CreateAttribute(TfToken("note"), SdfValueTypeNames->Double).Set(number);
            if (action == 7) prim.RemoveProperty(TfToken("note"));
            if (action == 8) prim.SetInstanceable(pick(2) == 0);
            if (action == 9 && path.GetName() == "New") stage->RemovePrim(path);
            if (action == 10)
                prim.CreateRelationship(TfToken("friend")).SetTargets({SdfPath(paths[pick(paths.size())])});
            if (action == 11) prim.SetMetadata(TfToken("comment"), std::to_string(number));
            if (action == 11 && pick(2)) prim.SetDisplayName(pick(3) ? "Name " + std::to_string(number) : "");
        }
        workbench.settle();
        std::erase_if(expanded, [&](const SdfPath& path) { return !stage->GetPrimAtPath(path); });
        // A person looks around too.
        const SdfPath path(paths[pick(paths.size())]);
        if (pick(4) == 0 && stage->GetPrimAtPath(path)) {
            check_succeeds(workbench, {SelectPrims{{path}}});
            for (auto parent = path.GetParentPath(); !parent.IsEmpty(); parent = parent.GetParentPath())
                expanded.insert(parent);
        }
        if (pick(4) == 0 && workbench.selection().size() == 1 &&
            stage->GetPrimAtPath(workbench.selection().front()).HasProperty(TfToken("note")))
            check_succeeds(workbench, {SelectProperty{"note"}});
        if (pick(10) == 0) {
            const auto before = kinds;
            kinds = {pick(2) == 0, pick(2) == 0, pick(2) == 0, pick(2) == 0};
            check_succeeds(workbench, {ShowPrimKinds{kinds}});
            // The same kinds again change nothing, even if a selected prim has become one of those that they hide.
            for (const auto& each : workbench.selection())
                check(kinds == before || shows(kinds, stage->GetPrimAtPath(each)));
        }
        if (pick(10) == 0) {
            display_names = !display_names;
            check_succeeds(workbench, {UseDisplayNames{display_names}});
        }
        if (pick(20) == 0) {
            search = search.empty() ? "e" : "";
            check_succeeds(workbench, {SearchPrims{search}});
        }

        const auto selection = workbench.selection();
        const auto selected = selection.empty() ? SdfPath() : selection.front();
        check(*workbench.prim_rows() ==
              read_prim_rows(stage,
                             {.expanded = expanded, .search = search, .kinds = kinds, .display_names = display_names},
                             workbench.time(), 0));
        check(workbench.property_rows()->prim == selected &&
              workbench.property_rows()->rows == read_property_rows(stage, selected, 0, 0).rows &&
              workbench.property_rows()->variant_sets == read_property_rows(stage, selected, 0, 0).variant_sets &&
              workbench.property_rows()->in_instance == read_property_rows(stage, selected, 0, 0).in_instance);
        const auto inspected =
            workbench.property().empty() ? selected : selected.AppendProperty(TfToken(workbench.property()));
        check(workbench.metadata_rows()->object == inspected &&
              workbench.metadata_rows()->rows == read_metadata_rows(stage, inspected, 0).rows &&
              workbench.layer_rows()->rows == read_layer_rows(stage, inspected, 0, 0).rows &&
              workbench.composition_rows()->rows == read_composition_rows(stage, inspected, 0).rows);
        const auto value = read_value_rows(stage, inspected, {}, 0, 0);
        check(workbench.value_rows()->object == value.object && workbench.value_rows()->rows == value.rows &&
              workbench.value_rows()->state == value.state && workbench.value_rows()->type == value.type);
        check(*workbench.cameras() == find_cameras(stage));
        properties_compared += !workbench.property().empty();
        const auto kept = workbench.stage_bounds();
        const auto measured = bounds(stage, {SdfPath::AbsoluteRootPath()}, 0, Purposes{}).value_or(Sphere{});
        check(GfIsClose(kept.center, measured.center, 1e-6) && std::abs(kept.radius - measured.radius) < 1e-6);
        compared += workbench.prim_rows()->rows.size() > 4 && !workbench.selection().empty();
    }
    check(compared > 500 && properties_compared > 50);
}

// The bounds of a stage are kept in parts. After any edits they are those of the whole stage, also where the bounds of one
// prim depend on others elsewhere.
void keeps_bounds_in_parts() {
    const auto layer = SdfLayer::CreateAnonymous("parts.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Set" (kind = "group")
{
    def Xform "Turned" (kind = "component")
    {
        float xformOp:rotateZ = 30
        uniform token[] xformOpOrder = ["xformOp:rotateZ"]
        def Cube "Shape" { }
        def Cube "Proxy"
        {
            uniform token purpose = "proxy"
            double size = 5
            double3 xformOp:translate = (0, 200, 0)
            uniform token[] xformOpOrder = ["xformOp:translate"]
        }
        def Cube "Guide"
        {
            uniform token purpose = "guide"
            double size = 90
        }
    }
    def Xform "Hinted" (
        kind = "component"
        prepend apiSchemas = ["GeomModelAPI"]
    )
    {
        def Cube "Shape" { }
    }
    def Cube "Loose" { }
}
def Scope "Library"
{
    token visibility = "invisible"
    def Xform "Ball"
    {
        def Sphere "Shape" { }
    }
    def PointInstancer "Few"
    {
        rel prototypes = </Library/Ball>
        int[] protoIndices = [0, 0]
        point3f[] positions = [(0, 0, 0), (3, 0, 0)]
    }
}
def PointInstancer "Many"
{
    rel prototypes = </Library/Few>
    int[] protoIndices = [0, 0]
    point3f[] positions = [(0, 0, 0), (0, 40, 0)]
}
class "Deep"
{
    def Cube "Shape" { }
}
class "Source"
{
    def Xform "Nested" (
        instanceable = true
        inherits = </Deep>
    )
    {
    }
    def Cube "Shape" { }
    def PointInstancer "Inner"
    {
        rel prototypes = </Source/Inner/Dot>
        int[] protoIndices = [0]
        point3f[] positions = [(0, 0, 9)]
        def Sphere "Dot" { }
    }
}
def Xform "One" (
    instanceable = true
    inherits = </Source>
)
{
}
def Xform "Two" (
    instanceable = true
    inherits = </Source>
)
{
}
def Xform "Figures" (prepend apiSchemas = ["SkelBindingAPI"])
{
    rel skel:animationSource = </Motion>
    def SkelRoot "Figure"
    {
        def Skeleton "Bones"
        {
            uniform token[] joints = ["A", "A/B"]
            uniform matrix4d[] bindTransforms = [( (1,0,0,0), (0,1,0,0), (0,0,1,0), (0,0,0,1) ), ( (1,0,0,0), (0,1,0,0), (0,0,1,0), (0,2,0,1) )]
            uniform matrix4d[] restTransforms = [( (1,0,0,0), (0,1,0,0), (0,0,1,0), (0,0,0,1) ), ( (1,0,0,0), (0,1,0,0), (0,0,1,0), (0,2,0,1) )]
        }
    }
}
def SkelAnimation "Motion"
{
    uniform token[] joints = ["A", "A/B"]
    float3[] translations = [(0, 0, 0), (0, 2, 0)]
    quatf[] rotations = [(1, 0, 0, 0), (1, 0, 0, 0)]
    half3[] scales = [(1, 1, 1), (1, 1, 1)]
}
)"));
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto stage = workbench.stage();
    const std::vector<const char*> paths{"/Set",
                                         "/Set/Turned",
                                         "/Set/Turned/Shape",
                                         "/Set/Turned/Proxy",
                                         "/Set/Turned/Guide",
                                         "/Set/Hinted",
                                         "/Set/Hinted/Shape",
                                         "/Set/Loose",
                                         "/Library",
                                         "/Library/Ball",
                                         "/Library/Ball/Shape",
                                         "/Library/Few",
                                         "/Many",
                                         "/Deep/Shape",
                                         "/Source/Shape",
                                         "/Source/Inner",
                                         "/Source/Inner/Dot",
                                         "/One",
                                         "/Two",
                                         "/Figures",
                                         "/Figures/Figure",
                                         "/Figures/Figure/Bones",
                                         "/Motion"};
    std::mt19937 random(11);
    const auto pick = [&](std::size_t count) { return std::size_t(random() % count); };
    TfErrorMark expected; // OpenUSD reports instancers whose prototypes are gone, and measures them as empty.
    std::map<std::string, int> moved; // How often an edit of one prim alone changed the bounds.
    for (int i = 0; i < 6000; ++i) {
        if (pick(20) == 0) {
            const auto purposes = workbench.display().purposes;
            check_succeeds(workbench, {ShowPurposes{{.guide = !purposes.guide, .proxy = pick(2) == 0}}});
        }
        const auto before = workbench.stage_bounds();
        const auto edits = 1 + pick(2);
        std::string edited;
        for (std::size_t edit = 0; edit < edits; ++edit) {
            const SdfPath path(paths[pick(paths.size())]);
            auto prim = stage->GetPrimAtPath(path);
            if (!prim) continue;
            const double number = double(1 + pick(60));
            edited = path.GetString();
            switch (pick(8)) {
                case 0:
                    prim.SetActive(pick(8) > 0);
                    break;
                case 1:
                    if (const UsdGeomImageable shown{prim})
                        shown.GetVisibilityAttr().Set(TfToken(pick(8) ? "inherited" : "invisible"));
                    break;
                case 2:
                    if (const UsdGeomImageable shown{prim})
                        shown.GetPurposeAttr().Set(TfToken(std::array{"default", "proxy", "guide"}[pick(3)]));
                    break;
                case 3: {
                    const char* kinds[] = {"group", "component", "subcomponent", "assembly"};
                    prim.SetMetadata(TfToken("kind"), TfToken(kinds[pick(4)]));
                    break;
                }
                case 4:
                    if (const auto hint = prim.GetAttribute(TfToken("extentsHint")); path.GetName() == "Hinted") {
                        if (hint.HasAuthoredValue())
                            prim.RemoveProperty(TfToken("extentsHint"));
                        else
                            prim.CreateAttribute(TfToken("extentsHint"), SdfValueTypeNames->Float3Array)
                                .Set(VtVec3fArray{GfVec3f(float(-number)), GfVec3f(1)});
                    }
                    break;
                case 5:
                    if (path == SdfPath("/Many"))
                        prim.GetRelationship(TfToken("prototypes"))
                            .SetTargets({SdfPath(pick(3) ? "/Library/Few" : "/Set/Turned")});
                    break;
                default:
                    // What shapes the prim itself.
                    if (const auto size = prim.GetAttribute(TfToken("size"))) size.Set(number);
                    if (const auto radius = prim.GetAttribute(TfToken("radius"))) radius.Set(number);
                    if (const auto turn = prim.GetAttribute(TfToken("xformOp:rotateZ"))) turn.Set(float(number));
                    if (path == SdfPath("/Library/Few"))
                        prim.GetAttribute(TfToken("positions"))
                            .Set(VtVec3fArray{GfVec3f(0), GfVec3f(float(number) * 10, 0, 0)});
                    if (path == SdfPath("/Motion"))
                        prim.GetAttribute(TfToken("translations"))
                            .Set(VtVec3fArray{GfVec3f(0), GfVec3f(0, float(number) * 4, 0)});
            }
        }
        workbench.settle();
        if (pick(3) == 0) continue; // Changes can also gather until a view asks.
        const auto kept = workbench.stage_bounds();
        const auto measured =
            bounds(stage, {SdfPath::AbsoluteRootPath()}, workbench.time(), workbench.display().purposes)
                .value_or(Sphere{});
        check(GfIsClose(kept.center, measured.center, 1e-5) && std::abs(kept.radius - measured.radius) < 1e-5);
        moved[edited] += edits == 1 && std::abs(kept.radius - before.radius) > 1e-5;
    }
    expected.Clear();
    // Otherwise the comparison would say nothing about those that others depend on.
    for (const auto* path :
         {"/Library/Ball/Shape", "/Library/Few", "/Set/Turned/Shape", "/Deep/Shape", "/Source/Shape", "/Motion"})
        if (moved[path] == 0) throw std::runtime_error(std::string("No edit of ") + path + " changed the bounds");
}

void browses(const std::string& fixture) {
    const SdfPath world("/World"), materials("/World/Materials");
    Workbench workbench;
    check(workbench.prim_rows()->rows.empty());
    check_refused(workbench, {ExpandPrim{world}});
    check_refused(workbench, {SearchPrims{"o"}});
    check_succeeds(workbench, {OpenStage{fixture}});
    check(tree(workbench) == "Camera\n+World\n" && workbench.prim_rows()->revision == 1);

    check_succeeds(workbench, {ExpandPrim{world}});
    const auto rows = workbench.prim_rows();
    check(tree(workbench) == "Camera\n-World\n Ground\n Hidden\n Object\n +Materials\n");
    // What changes no row keeps the object.
    check_succeeds(workbench, {ExpandPrim{world}});
    check_succeeds(workbench, {SelectPrims{{object}}});
    check(workbench.prim_rows() == rows);
    check_refused(workbench, {ExpandPrim{SdfPath("/Nothing")}});
    check_refused(workbench, {ExpandPrim{SdfPath("/World.points")}});

    // A collapsed branch remembers what was expanded below it.
    check_succeeds(workbench, {ExpandPrim{materials}});
    check_succeeds(workbench, {ExpandPrim{world, false}});
    check(tree(workbench) == "Camera\n+World\n");
    check_succeeds(workbench, {ExpandPrim{world}});
    check(tree(workbench) == "Camera\n-World\n Ground\n Hidden\n Object\n -Materials\n  +Green\n  +Orange\n");

    // Selecting a prim brings it into the tree.
    check_succeeds(workbench, {OpenStage{fixture}});
    check(tree(workbench) == "Camera\n+World\n");
    check_succeeds(workbench, {SelectPrims{{SdfPath("/World/Materials/Green")}}});
    check(tree(workbench) == "Camera\n-World\n Ground\n Hidden\n Object\n -Materials\n  +Green\n  +Orange\n");
}

void searches(const std::string& fixture) {
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    check_succeeds(workbench, {SearchPrims{"SURF"}});
    check(tree(workbench) == "-World\n -Materials\n  -Green\n   Surface\n  -Orange\n   Surface\n");
    check(workbench.prim_rows()->matches == 2 && workbench.prim_rows()->complete);

    // Folding a result does not touch the tree without a search, and selecting one shows it there.
    check_succeeds(workbench, {ExpandPrim{SdfPath("/World/Materials/Green"), false}});
    check(tree(workbench) == "-World\n -Materials\n  +Green\n  -Orange\n   Surface\n");
    check_succeeds(workbench, {ExpandPrim{SdfPath("/World/Materials/Green")}});
    check(tree(workbench) == "-World\n -Materials\n  -Green\n   Surface\n  -Orange\n   Surface\n");
    const auto rows = workbench.prim_rows();
    check_succeeds(workbench, {SelectPrims{{SdfPath("/World/Materials/Orange/Surface")}}});
    check(workbench.prim_rows() == rows);
    check_succeeds(workbench, {SearchPrims{"no such prim"}});
    check(workbench.prim_rows()->rows.empty() && workbench.prim_rows()->matches == 0);
    check_succeeds(workbench, {SearchPrims{}});
    check(tree(workbench) == "Camera\n-World\n Ground\n Hidden\n Object\n -Materials\n  +Green\n  -Orange\n"
                             "   Surface\n");

    // Too many matches are cut off, and say so.
    const auto many = SdfLayer::CreateAnonymous("many.usda");
    for (std::size_t i = 0; i <= PrimRows::match_limit; ++i)
        SdfCreatePrimInLayer(many, SdfPath("/Prim" + std::to_string(i)))->SetSpecifier(SdfSpecifierDef);
    check_succeeds(workbench, {OpenStage{many->GetIdentifier()}});
    check(workbench.prim_rows()->search.empty() && workbench.prim_rows()->rows.size() == PrimRows::match_limit + 2);
    check_succeeds(workbench, {SearchPrims{"prim"}});
    check(!workbench.prim_rows()->complete && workbench.prim_rows()->matches == PrimRows::match_limit &&
          workbench.prim_rows()->rows.size() == PrimRows::match_limit + 1);
}

void shows_what_usdview_shows() {
    const auto layer = SdfLayer::CreateAnonymous("kinds.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def "Off" (
    active = false
)
{
    def "Child"
    {
    }
}
over "Undefined"
{
}
class "Abstract"
{
    def "Part"
    {
    }
}
def "Instance" (
    instanceable = true
    references = </Abstract>
)
{
}
)"));
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check(tree(workbench) == "Off!\n+Instance\n");
    // Prims in an instance can be seen, found and selected.
    check_succeeds(workbench, {SearchPrims{"part"}});
    check(tree(workbench) == "-Instance\n Part\n");
    check_succeeds(workbench, {SelectPrims{{SdfPath("/Instance/Part")}}});
    check_succeeds(workbench, {SearchPrims{}});
    check(tree(workbench) == "Off!\n-Instance\n Part\n");

    // The tree follows the stage. A prim that comes back is not expanded.
    const auto stage = workbench.stage();
    const auto before = workbench.prim_rows();
    stage->DefinePrim(SdfPath("/Added/Child"));
    check(workbench.prim_rows() == before);
    workbench.settle();
    check(tree(workbench) == "Off!\n-Instance\n Part\n+Added\n" && workbench.prim_rows()->revision == 2);
    check_succeeds(workbench, {ExpandPrim{SdfPath("/Added")}});
    check(tree(workbench) == "Off!\n-Instance\n Part\n-Added\n Child\n");
    stage->RemovePrim(SdfPath("/Added"));
    workbench.settle();
    stage->DefinePrim(SdfPath("/Added/Child"));
    workbench.settle();
    check(tree(workbench) == "Off!\n-Instance\n Part\n+Added\n");
}

// The properties as text: one line for each, with * after the name of an animated one.
std::string properties(const Workbench& workbench) {
    std::string result;
    for (const auto& row : workbench.property_rows()->rows) {
        result += row.name + (row.animated ? "*" : "");
        if (row.state == PropertyRow::State::value) result += " = " + row.value;
        if (row.state == PropertyRow::State::blocked) result += " blocked";
        if (row.relationship || !row.targets.empty()) result += " -> " + row.targets;
        result += "\n";
    }
    return result;
}

void inspects(const std::string& fixture) {
    Workbench workbench;
    check(workbench.property_rows()->rows.empty() && workbench.property_rows()->prim.IsEmpty());
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.property_rows()->rows.empty());
    check_succeeds(workbench, {SelectPrims{{object}}});
    const auto shown = workbench.property_rows();
    check(shown->prim == object && shown->revision == 1 && shown->time == 0);
    const auto has = [&](const std::string& line) {
        return properties(workbench).find(line + "\n") != std::string::npos;
    };
    check(has("faceVertexCounts = int[1]: [4]") && has("faceVertexIndices = int[4]: [0, 1, 2, 3]"));
    check(has("subdivisionScheme = none") && has("material:binding -> /World/Materials/Orange"));
    check(has("doubleSided = false") && has("normals") && has("proxyPrim -> ")); // Built into the schema.
    check(has("xformOp:translate* = (-0.5, 0, 0)"));

    // Values follow the time, and a new object says so.
    check_succeeds(workbench, {SetTime{0}});
    check_succeeds(workbench, {SelectPrims{{object}}});
    check(workbench.property_rows() == shown);
    check_succeeds(workbench, {SetTime{36}});
    check(workbench.property_rows() != shown && workbench.property_rows()->time == 36);
    check(has("xformOp:translate* = (0.25, 0, 0)") && shown->rows.size() == workbench.property_rows()->rows.size());

    // Without an animated value, time changes nothing.
    check_succeeds(workbench, {SelectPrims{{ground}}});
    const auto still = workbench.property_rows();
    check(still->prim == ground);
    check_succeeds(workbench, {SetTime{12}});
    check(workbench.property_rows() == still);

    // Only a single prim has its properties shown.
    check_succeeds(workbench, {SelectPrims{{ground, object}}});
    check(workbench.property_rows()->rows.empty() && workbench.property_rows()->prim.IsEmpty());
    check_succeeds(workbench, {SelectPrims{{SdfPath("/World/Materials/Orange")}}});
    check(has("outputs:surface -> /World/Materials/Orange/Surface.outputs:surface"));

    // A change on the stage reaches the rows once it is settled.
    check_succeeds(workbench, {SelectPrims{{ground}}});
    const auto stage = workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    stage->GetPrimAtPath(ground).GetAttribute(TfToken("doubleSided")).Set(true);
    workbench.settle();
    check(has("doubleSided = true") && workbench.property_rows()->revision == 2);
    stage->GetPrimAtPath(ground).SetActive(false);
    workbench.settle();
    check(workbench.selection() == SdfPathVector{ground} && workbench.property_rows()->prim == ground);
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.property_rows()->rows.empty());
}

void summarizes_values() {
    const auto layer = SdfLayer::CreateAnonymous("values.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def "Values"
{
    custom asset asset = @textures/a.png@
    custom string b = "one\ntwo"
    custom int Blocked = None
    custom int[] edge = [1, 2, 3, 4, 5, 6]
    custom int[] empty = []
    custom matrix2d matrix = ( (1, 0), (0, 1) )
    custom rel none
    custom int unset
    custom token[] words = ["x", "y"]
    custom rel z = [</A>, </B>, </C>, </D>, </E>, </F>, </G>, </H>]
}
)"));
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check_succeeds(workbench, {SelectPrims{{SdfPath("/Values")}}});
    // Ordered without regard to case.
    check(properties(workbench) == "asset = @textures/a.png@\nb = one two\nBlocked blocked\n"
                                   "edge = int[6]: [1, 2, 3, 4, 5, 6]\nempty = int[0]\n"
                                   "matrix = ( (1, 0), (0, 1) )\nnone -> \nunset\nwords = token[2]: [x, y]\n"
                                   "z -> /A, /B, /C, ..., /F, /G, /H\n");

    // Neither a large array nor a long or malformed text gives a long or malformed line.
    const auto prim = workbench.stage()->GetPrimAtPath(SdfPath("/Values"));
    VtIntArray many(1000000);
    for (std::size_t i = 0; i < many.size(); ++i) many[i] = int(i);
    prim.GetAttribute(TfToken("edge")).Set(many);
    prim.GetAttribute(TfToken("b")).Set("\xff\xe3\x81\x82" + std::string(1000000, 'a'));
    prim.GetAttribute(TfToken("words")).Set(VtTokenArray(7, TfToken(std::string(1000, 'w'))));
    workbench.settle();
    const auto value = [&](const char* name) {
        for (const auto& row : workbench.property_rows()->rows)
            if (row.name == name) return row.value;
        throw std::runtime_error(std::string("No property ") + name);
    };
    check(value("edge") == "int[1000000]: [0, 1, 2, ..., 999997, 999998, 999999]");
    check(value("b") == "\xef\xbf\xbd\xe3\x81\x82" + std::string(238, 'a') + "...");
    check(value("words").starts_with("token[7]: [www") && value("words").size() == 243);
}

std::string text(const MetadataRows& metadata) {
    std::string result;
    for (const auto& [name, value] : metadata.rows) result += name + " = " + value + "\n";
    return result;
}
std::string text(const LayerRows& layers) {
    std::string result;
    for (const auto& row : layers.rows)
        result += std::string(row.depth, ' ') + row.layer + (row.state == LayerRow::State::muted ? " muted" : "") +
                  (row.state == LayerRow::State::missing ? " missing" : "") +
                  (row.offset.empty() ? "" : " (" + row.offset + ")") +
                  (row.path.empty() ? "" : " <" + row.path + ">") + (row.value.empty() ? "" : " " + row.value) + "\n";
    return result;
}
std::string text(const CompositionRows& composition) {
    std::string result;
    for (const auto& row : composition.rows)
        result += std::string(row.depth, ' ') + row.layer + " " + row.arc + " <" + row.path + ">" +
                  (!row.has_opinion  ? ""
                   : row.contributes ? " yes"
                                     : " unused") +
                  "\n";
    return result;
}

void explains_composition() {
    const Files files;
    files.write("model.usda", R"(def "Model" (
    kind = "component"
    customData = {
        int from = 1
    }
) {
    double size = 1
    double moving.timeSamples = { 0: 1, 10: 2 }
}
class "Look" {}
)");
    files.write("weak.usda",
                "over \"Prim\" (active = true) {\n double size = 2\n double moving.timeSamples = { 1: 5 }\n}\n");
    files.write("off.usda", "over \"Prim\" {\n double size = 3\n}\n");
    files.write("root.usda", R"((
    subLayers = [@./weak.usda@ (offset = 10; scale = 2), @./off.usda@, @./missing.usda@]
)
class "Class" {}
def "Prim" (
    assetInfo = {
        string name = "a\nname"
    }
    inherits = </Class>
    references = @./model.usda@</Model>
    prepend apiSchemas = ["CollectionAPI:one"]
) {
    double size = None
    rel to = [</Class>, </Prim>]
    int[] many (
        doc = "text"
    )
}
def "Shared" (
    instanceable = true
    references = </Prim>
) {}
def "Holder" {
    def "Below" {}
}
def "Instance" (
    instanceable = true
    references = </Holder>
) {}
)");
    Workbench workbench;
    check_refused(workbench, {SelectProperty{"size"}});
    check(workbench.metadata_rows()->rows.empty() && workbench.layer_rows()->rows.empty() &&
          workbench.composition_rows()->rows.empty());
    check(workbench.execute({OpenStage{files.path("root.usda")}}).outcome == Outcome::succeeded);
    check(workbench.metadata_rows()->rows.empty() && workbench.layer_rows()->object.IsEmpty());
    const auto stage = workbench.stage();
    const SdfPath prim("/Prim");
    const auto metadata = [&] { return text(*workbench.metadata_rows()); };
    const auto layers = [&] { return text(*workbench.layer_rows()); };
    const auto composition = [&] { return text(*workbench.composition_rows()); };

    // The root has the layers of the stage, also those that are not used.
    check_succeeds(workbench, {SelectPrims{{SdfPath::AbsoluteRootPath()}}});
    check(layers() == "~session~\nroot.usda\n weak.usda (10, 2)\n off.usda\n missing.usda missing\n");
    check(metadata().starts_with("[object type] = Prim\n[applied API schemas] = \n[path] = /\n"));
    check(composition().ends_with("root.usda root </> yes\n weak.usda sublayer </> yes\n off.usda sublayer </> yes\n"));
    stage->MuteLayer(files.path("off.usda"));
    workbench.settle();
    check(layers() == "~session~\nroot.usda\n weak.usda (10, 2)\n off.usda muted\n missing.usda missing\n");
    stage->UnmuteLayer(files.path("off.usda"));

    // A prim has the layers that say something about it, from strong to weak, and all metadata.
    check_succeeds(workbench, {SelectPrims{{prim}}});
    check(
        layers() ==
        "root.usda </Prim> {apiSchemas: prepend [CollectionAPI:one], assetInfo: {name: a name}, inheritPaths: [/Class], "
        "references: [@./model.usda@</Model>], specifier: def}\n"
        "weak.usda (10, 2) </Prim> {active: true, specifier: over}\noff.usda </Prim> {specifier: over}\n"
        "root.usda </Class> {specifier: class}\n"
        "model.usda </Model> {customData: {from: 1}, kind: component, specifier: def}\n");
    check(metadata() ==
          "[object type] = Prim\n[applied API schemas] = CollectionAPI:one\n[path] = /Prim\n"
          "active = true\nassetInfo = {name: a name}\nkind = component\napiSchemas = [CollectionAPI:one]\n"
          "customData = {from: 1}\ninherits = /Class\nreferences = [@./model.usda@</Model>]\n"
          "specifier = def\n");
    const std::string composed = "root.usda root </Prim> yes\n weak.usda sublayer </Prim> yes\n"
                                 " off.usda sublayer </Prim> yes\n root.usda inherit </Class> yes\n"
                                 "  weak.usda sublayer </Class>\n  off.usda sublayer </Class>\n"
                                 " model.usda reference </Model> yes\n";
    check(composition() == composed);

    // A property has its own, but is composed as its prim is. Selecting it keeps the prim selected.
    const auto selects = [&](const char* name) {
        check_succeeds(workbench, {SelectProperty{name}});
        check(workbench.property() == name && workbench.selection() == SdfPathVector{prim});
    };
    selects("size");
    check(composition() == composed);
    check(layers() == "root.usda </Prim.size> (blocked)\nweak.usda (10, 2) </Prim.size> 2\noff.usda </Prim.size> 3\n"
                      "model.usda </Model.size> 1\n");
    check(metadata() == "[object type] = Attribute\n[path] = /Prim.size\ncustom = false\ntypeName = double\n"
                        "variability = varying\n");
    selects("moving");
    check(layers() == "weak.usda (10, 2) </Prim.moving> 1 time sample\nmodel.usda </Model.moving> 2 time samples\n");
    selects("to");
    check(layers() == "root.usda </Prim.to> [/Class, /Prim]\n" &&
          metadata().starts_with("[object type] = Relationship\n"));
    selects("many");
    check(layers() == "root.usda </Prim.many>\n" && metadata().find("documentation = text\n") != std::string::npos);
    check_refused(workbench, {SelectProperty{"nothing"}});
    check_refused(workbench, {SelectProperty{"not a name"}});

    // An edit is in the session layer, which is then the strongest. A property that is gone is not selected any more.
    stage->SetEditTarget(stage->GetSessionLayer());
    selects("size");
    stage->GetPrimAtPath(prim).GetAttribute(TfToken("size")).Set(7.);
    workbench.settle();
    check(layers().starts_with("~session~ </Prim.size> 7\nroot.usda ") && workbench.property() == "size");
    check(composition() == "~session~ root </Prim> yes\n" + composed);
    stage->GetPrimAtPath(prim).CreateAttribute(TfToken("gone"), SdfValueTypeNames->Int);
    check_succeeds(workbench, {SelectProperty{"gone"}});
    stage->GetPrimAtPath(prim).RemoveProperty(TfToken("gone"));
    workbench.settle();
    check(workbench.property().empty() && workbench.take_diagnostics().size() == 1);
    check(workbench.metadata_rows()->object == prim && workbench.layer_rows()->object == prim);

    // Any selection of prims ends that of a property, and only one prim can have one.
    selects("size");
    check_succeeds(workbench, {ReopenStage{}});
    check(workbench.property() == "size");
    check_succeeds(workbench, {SelectPrims{{prim}}});
    check(workbench.property().empty() && workbench.metadata_rows()->object == prim);
    check_succeeds(workbench, {SelectPrims{{prim, SdfPath("/Holder")}}});
    check(metadata().empty() && layers().empty() && composition().empty());
    check_refused(workbench, {SelectProperty{"size"}});

    // What instances share is composed where it comes from.
    check_succeeds(workbench, {SelectPrims{{SdfPath("/Instance/Below")}}});
    check(layers() == "root.usda </Holder/Below> {specifier: def}\n");
    check(composition().find(" root.usda reference </Holder> yes\n") != std::string::npos);
}

// The kinds of prims that the tree leaves out at first.
void shows_kinds_of_prims() {
    const auto layer = SdfLayer::CreateAnonymous("kinds.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Shown" {
    def Cube "Off" (active = false) {}
    over "Part" {
        def Cube "Below" {}
    }
}
class Xform "Class" {
    def Cube "Model" {}
}
over "Over" {}
def "One" (
    instanceable = true
    references = </Class>
) {}
)"));
    Workbench workbench;
    check_refused(workbench, {ShowPrimKinds{}});
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    for (const char* path : {"/Shown", "/Class", "/One"}) check_succeeds(workbench, {ExpandPrim{SdfPath(path), true}});
    check(tree(workbench) == "-Shown\n Off!\n-One\n Model\n");
    const auto show = [&](PrimKinds kinds) {
        check_succeeds(workbench, {ShowPrimKinds{kinds}});
        check(workbench.prim_kinds() == kinds);
    };
    show({.inactive = false});
    check(tree(workbench) == "Shown\n-One\n Model\n");
    show({.undefined = true});
    check(tree(workbench) == "-Shown\n Off!\n +Part\nOver\n-One\n Model\n");
    show({.abstract = true});
    check(tree(workbench) == "-Shown\n Off!\n-Class\n Model\n-One\n Model\n");
    show({.prototypes = true});
    const auto prototype = workbench.stage()->GetPrototypes().front().GetPath();
    check(tree(workbench) == "-Shown\n Off!\n-One\n Model\n+" + prototype.GetName() + "\n");

    // Each row says what it is.
    show({.undefined = true, .abstract = true});
    const auto row = [&](const char* path) {
        const auto& rows = workbench.prim_rows()->rows;
        return *std::ranges::find(rows, SdfPath(path), &PrimRow::path);
    };
    check(row("/Shown").type == "Xform" && row("/Shown").defined && !row("/Shown").abstract);
    check(row("/Over").type.empty() && !row("/Over").defined && row("/Class/Model").abstract);

    // A search looks through the same prims.
    check_succeeds(workbench, {SearchPrims{"model"}});
    check(workbench.prim_rows()->matches == 2);
    show({.prototypes = true});
    check(workbench.prim_rows()->matches == 2 && workbench.prim_rows()->rows.back().path.HasPrefix(prototype));
    show({});
    check(workbench.prim_rows()->matches == 1);
    check_succeeds(workbench, {SearchPrims{}});

    // What is hidden is not selected any more, and what stays keeps its property.
    const SdfPath off("/Shown/Off"), one("/One");
    check_succeeds(workbench, {SelectPrims{{off, one}}});
    show({.inactive = false});
    check(workbench.selection() == SdfPathVector{one} && workbench.property_rows()->prim == one);
    show({.prototypes = true});
    check_succeeds(workbench, {SelectPrims{{prototype.AppendChild(TfToken("Model"))}}});
    check_succeeds(workbench, {SelectProperty{"size"}});
    show({.prototypes = true, .abstract = true});
    check(workbench.property() == "size");
    show({});
    check(workbench.selection().empty() && workbench.property().empty() && workbench.value_rows()->rows.empty());

    // A new instance brings a prototype, although no row above it is shown. Another stage shows the same kinds.
    show({.prototypes = true});
    check(tree(workbench).ends_with(prototype.GetName() + "\n Model\n"));
    layer->GetPrimAtPath(SdfPath("/One"))->SetInstanceable(false);
    workbench.settle();
    check(tree(workbench) == "-Shown\n Off!\n-One\n Model\n");
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check(workbench.prim_kinds() == PrimKinds{.prototypes = true});
}

void slices() {
    using Slice = ValueSlice;
    check(parse_slice("") == Slice{} && parse_slice(" : ") == Slice{} && parse_slice("::") == Slice{});
    check(parse_slice("5") == Slice{.stop = 5} && parse_slice("1:-2") == Slice{1, -2});
    check(parse_slice("+3::-1") == Slice{.start = 3, .step = -1});
    for (const char* text : {"a", "1:2:0", "1:2:3:4", "1.5", "--1", "+-1", "1 2", "99999999999999999999", "-", "+"})
        check(!parse_slice(text));
    for (const Slice& slice : {Slice{}, {.stop = 5}, {1, -2}, {.step = -1}, {1, 2, 3}})
        check(parse_slice(describe(slice)) == slice);
    check(describe(Slice{}).empty() && describe(Slice{.step = -1}) == "::-1");
}

void lists_values() {
    const auto layer = SdfLayer::CreateAnonymous("values.usda");
    check(layer->ImportFromString(R"(#usda 1.0
(
    endTimeCode = 20
)
def "Prim" {
    int[] some = [10, 11, 12, 13, 14]
    int[] none = []
    int[] blocked = None
    int[] moving.timeSamples = { 0: [1], 10: [1, 2] }
    string text = """one
two	three"""
    matrix2d matrix = ((1, 2), (3, 4))
    bool yes = 1
    rel to = [</Prim>, </Other>]
    double curve.spline = {
        bezier,
        pre: held,
        post: linear,
        5: 1; post held,
        10: 2 & 4; post curve (1, 0.5),
        15: 6; pre (2, 0),
    }
}
)"));
    Workbench workbench;
    check(workbench.value_rows()->kind == ValueRows::Kind::none);
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check_succeeds(workbench, {SelectPrims{{SdfPath("/Prim")}}});
    check_refused(workbench, {SliceValue{{.start = 1}}});
    check(workbench.value_rows()->object.IsEmpty());
    const auto rows = [&] {
        std::string result;
        for (const auto& row : workbench.value_rows()->rows)
            result += (row.index.empty() ? "" : row.index + ": ") + row.value + "\n";
        return result;
    };
    const auto select = [&](const char* name) {
        check_succeeds(workbench, {SelectProperty{name}});
        return workbench.value_rows();
    };
    const auto slice = [&](const char* text) {
        check_succeeds(workbench, {SliceValue{*parse_slice(text)}});
        check(workbench.value_rows()->size == 5);
        return rows();
    };

    // Which elements a slice has, as in Python.
    check(select("some")->kind == ValueRows::Kind::array && workbench.value_rows()->type == "int[]");
    check(rows() == "0: 10\n1: 11\n2: 12\n3: 13\n4: 14\n" && workbench.value_rows()->complete);
    check(slice("2") == "0: 10\n1: 11\n" && slice("3:") == "3: 13\n4: 14\n" && slice("-2:") == "3: 13\n4: 14\n");
    check(slice("::2") == "0: 10\n2: 12\n4: 14\n" && slice("::-2") == "4: 14\n2: 12\n0: 10\n");
    check(slice("1:-3") == "1: 11\n" && slice("3:1").empty() && slice("-99:1") == "0: 10\n" && slice("9:").empty());
    check(slice("9:-99:-3") == "4: 14\n1: 11\n" && slice("3:1:-1") == "3: 13\n2: 12\n" && slice("-99::-1").empty());
    check(slice("::9223372036854775807") == "0: 10\n" && slice("::-9223372036854775808") == "4: 14\n");
    check(slice("-9223372036854775808:9223372036854775807:4") == "0: 10\n4: 14\n");
    check_refused(workbench, {SliceValue{{.step = 0}}});
    const auto kept = workbench.value_rows();
    check_succeeds(workbench, {SetTime{5}});
    check_succeeds(workbench, {SliceValue{workbench.value_slice()}});
    check(workbench.value_rows() == kept);

    // Another property starts with all of its elements.
    check(select("moving")->rows.size() == 1 && workbench.value_slice() == ValueSlice{});
    check_succeeds(workbench, {SetTime{12}});
    check(rows() == "0: 1\n1: 2\n");
    check(select("none")->state == PropertyRow::State::value && workbench.value_rows()->size == 0);
    check(select("blocked")->state == PropertyRow::State::blocked && workbench.value_rows()->rows.empty());

    // Other values are whole, by lines.
    check(select("text")->kind == ValueRows::Kind::single && rows() == "one\ntwo three\n");
    select("matrix");
    check(rows() == "(1, 2)\n(3, 4)\n");
    select("yes");
    check(rows() == "true\n");
    check(select("to")->kind == ValueRows::Kind::targets && rows() == "0: /Prim\n1: /Other\n");

    // A spline has its knots and a curve over the stage's time range.
    const auto spline = select("curve");
    check(spline->kind == ValueRows::Kind::spline && spline->type == "double" && !spline->animated);
    check(spline->extrapolation == "held before, linear after" && spline->size == 3 && spline->rows.empty());
    check(spline->knots == std::vector<KnotRow>{{"5", "1", "held"},
                                                {"10", "2 to 4", "curve", "", "width 1, slope 0.5"},
                                                {"15", "6", "held", "width 2, slope 0"}});
    check(spline->curve.size() == ValueRows::curve_samples && spline->curve_start == 0 && spline->curve_end == 20);
    check(spline->curve[0] == 1 && spline->curve[199] == 1 && spline->curve[200] == 4 && spline->curve[300] == 6);
    check_succeeds(workbench, {SetTime{3}});
    check(workbench.value_rows() == spline);
    layer->SetEndTimeCode(0);
    workbench.settle();
    check(workbench.value_rows()->curve_start == 5 && workbench.value_rows()->curve_end == 15);

    // Of a long value only a part is listed, which says so. A line has a limit too.
    const auto prim = workbench.stage()->GetPrimAtPath(SdfPath("/Prim"));
    prim.GetAttribute(TfToken("some")).Set(VtIntArray(1000000, 7));
    check(select("some")->rows.size() == ValueRows::row_limit && !workbench.value_rows()->complete);
    check(workbench.value_rows()->size == 1000000 && workbench.value_rows()->chosen == 1000000);
    check_succeeds(workbench, {SliceValue{*parse_slice("-5000:")}});
    check(workbench.value_rows()->complete && workbench.value_rows()->rows.back().index == "999999");
    prim.GetAttribute(TfToken("text")).Set(std::string(1000, 'x') + "\n\xff");
    check(select("text")->rows.size() == 6 && workbench.value_rows()->rows[4].value.size() == 40 &&
          workbench.value_rows()->rows[5].value == "\xef\xbf\xbd");
    prim.GetAttribute(TfToken("text")).Set(std::string(1000000, '\n'));
    workbench.settle();
    check(workbench.value_rows()->rows.size() == ValueRows::row_limit && !workbench.value_rows()->complete);
}

void passes_time(const std::string& fixture) {
    // The fixture has 48 time codes at 24 per second, from 0.
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    workbench.advance(1);
    check(workbench.time() == 0 && !workbench.animating());
    check_succeeds(workbench, {SetPlaying{true}});
    check(workbench.animating());
    workbench.advance(0.5);
    check(std::abs(workbench.time() - 12) < 1e-9);
    workbench.advance(2);
    check(std::abs(workbench.time() - 12) < 1e-9);
    check_succeeds(workbench, {SetTime{-10}});
    check(workbench.time() == -10);
    workbench.advance(0);
    check(std::abs(workbench.time() - 38) < 1e-9);
    check_refused(workbench, {SetTime{std::numeric_limits<double>::quiet_NaN()}});
    check_refused(workbench, {SetTime{std::numeric_limits<double>::infinity()}});
    check(workbench.revision() == 1);

    const auto still = SdfLayer::CreateAnonymous("still.usda");
    check_succeeds(workbench, {OpenStage{still->GetIdentifier()}});
    check_succeeds(workbench, {SetPlaying{true}});
    workbench.advance(1);
    check(workbench.playing() && !workbench.animating() && workbench.time() == 0);
}

void steps_through_frames(const std::string& fixture) {
    Workbench workbench;
    check_refused(workbench, {StepTime{}});
    check_succeeds(workbench, {OpenStage{fixture}});
    const auto step = [&](double from, int frames) {
        check_succeeds(workbench, {SetTime{from}});
        check_succeeds(workbench, {StepTime{frames}});
        return workbench.time();
    };
    check(step(0, 1) == 1 && step(1, -1) == 0 && step(5, 0) == 5 && step(5.5, 0) == 5.5 && step(2, 10) == 12);
    check(step(48, 1) == 0 && step(0, -1) == 48 && step(0, -50) == 48 && step(0, 100) == 2);
    // From between frames, and from outside the range.
    check(step(5.5, 1) == 6 && step(5.5, -1) == 5 && step(6 - 1e-9, 1) == 7 && step(6 + 1e-9, -1) == 5);
    check(step(-10, 1) == 0 && step(-10, -1) == 48 && step(60, 1) == 0 && step(60, -1) == 48);
    check(workbench.revision() == 1);

    // Frames of half a time code, and a range that ends between two of them.
    const auto layer = SdfLayer::CreateAnonymous("frames.usda");
    check(layer->ImportFromString("#usda 1.0\n(\n startTimeCode = 1\n endTimeCode = 2.75\n timeCodesPerSecond = 24\n"
                                  " framesPerSecond = 48\n)\n"));
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check(workbench.frame_length() == 0.5 && workbench.time() == 1);
    check(step(1, 1) == 1.5 && step(1, -1) == 2.5 && step(2.5, 1) == 1 && step(2.75, 1) == 1 && step(2.75, -1) == 2.5);
    layer->SetFramesPerSecond(0);
    workbench.settle();
    check(workbench.frame_length() == 1);

    check_succeeds(workbench, {OpenStage{SdfLayer::CreateAnonymous("still.usda")->GetIdentifier()}});
    check_refused(workbench, {StepTime{}});
}

void limits_playback(const std::string& fixture) {
    Workbench workbench;
    check_refused(workbench, {SetPlaybackRange{{1, 2}}});
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.playback_range() == TimeRange{0, 48});
    check_succeeds(workbench, {SetPlaybackRange{{12, 24}}});
    check(workbench.playback_range() == TimeRange{12, 24} && workbench.time() == 12);
    check_succeeds(workbench, {SetPlaying{true}});
    workbench.advance(0.75); // 18 time codes in a range of 12.
    check(std::abs(workbench.time() - 18) < 1e-9);
    check_succeeds(workbench, {SetTime{24}});
    check_succeeds(workbench, {StepTime{}});
    check(workbench.time() == 12);
    check_refused(workbench, {SetPlaybackRange{{24, 12}}});
    check_refused(workbench, {SetPlaybackRange{{0, std::numeric_limits<double>::infinity()}}});
    check_refused(workbench, {SetPlaybackRange{{std::numeric_limits<double>::quiet_NaN(), 1}}});
    // One time is a range without playback.
    check_succeeds(workbench, {SetPlaybackRange{{6, 6}}});
    check(workbench.playing() && !workbench.animating() && workbench.time() == 6);
    check_refused(workbench, {StepTime{}});

    // The range stays when the stage's own changes or the stage is reopened, but not when another is opened.
    const auto layer = SdfLayer::CreateAnonymous("range.usda");
    layer->SetStartTimeCode(1);
    layer->SetEndTimeCode(10);
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check(workbench.playback_range() == TimeRange{1, 10});
    check_succeeds(workbench, {SetPlaybackRange{{2, 5}}});
    layer->SetEndTimeCode(20);
    workbench.settle();
    check(workbench.playback_range() == TimeRange{2, 5});
    check_succeeds(workbench, {ReopenStage{}});
    check(workbench.playback_range() == TimeRange{2, 5});
    // The stage's own range follows the stage again.
    check_succeeds(workbench, {SetPlaybackRange{{1, 20}}});
    layer->SetEndTimeCode(30);
    workbench.settle();
    check(workbench.playback_range() == TimeRange{1, 30} && workbench.time() == 2);
}

// Where a square viewport shows a point: from -1 to 1 in x and y, and in depth between the clipping planes.
GfVec3d shown(const Workbench& workbench, const GfVec3d& point) {
    const auto frustum = workbench.camera().GetFrustum();
    return (frustum.ComputeViewMatrix() * frustum.ComputeProjectionMatrix()).Transform(point);
}

bool close(const GfVec3d& a, const GfVec3d& b, double tolerance = 1e-5) { return GfIsClose(a, b, tolerance); }
bool same_place(const GfVec3d& a, const GfVec3d& b) { return close({a[0], a[1], 0}, {b[0], b[1], 0}); }
GfVec3d eye(const Workbench& workbench) { return workbench.camera().GetFrustum().GetPosition(); }
GfVec3d direction(const Workbench& workbench) { return workbench.camera().GetFrustum().ComputeViewDirection(); }

void moves_the_camera(const std::string& fixture) {
    Workbench workbench;
    check_refused(workbench, {OrbitCamera{}});
    check_refused(workbench, {FrameSelection{}});
    check_refused(workbench, {ResetCamera{}});
    check_succeeds(workbench, {OpenStage{fixture}});

    // At first the whole stage is in view, which reaches from (-3, -3, -1) to (3, 0.4, 0).
    const GfVec3d center(0, -1.3, -0.5);
    const auto fits = [&] {
        for (const double x : {-3., 3.})
            for (const double y : {-3., 0.4})
                for (const double z : {-1., 0.}) {
                    const auto at = shown(workbench, {x, y, z});
                    if (GfMax(GfAbs(at[0]), GfAbs(at[1]), GfAbs(at[2])) >= 1) return false;
                }
        return true;
    };
    check(workbench.scene_camera().IsEmpty() && fits());
    check(same_place(shown(workbench, center), {0, 0, 0}) && close(direction(workbench), {0, 0, -1}));
    const auto first = workbench.camera();
    const auto distance = (eye(workbench) - center).GetLength();

    // It goes around the point it looks at.
    check_succeeds(workbench, {OrbitCamera{90, 0}});
    check(close(eye(workbench), center - GfVec3d(distance, 0, 0)) && fits());
    check_succeeds(workbench, {OrbitCamera{-90, 30}});
    check(std::abs(eye(workbench)[1] - center[1] - distance / 2) < 1e-6 && fits());
    check(std::abs((eye(workbench) - center).GetLength() - distance) < 1e-6);
    check_succeeds(workbench, {OrbitCamera{0, 330}});
    check(close(eye(workbench), center + GfVec3d(0, 0, distance)));

    // A pan by the visible height moves the middle to the edge of the view.
    check_succeeds(workbench, {PanCamera{0, workbench.view_height(1) / 2}});
    check(same_place(shown(workbench, center), {0, -1, 0}));
    check_succeeds(workbench, {PanCamera{workbench.view_height(1) / 4, -workbench.view_height(1) / 2}});
    check(same_place(shown(workbench, center), {-0.5, 0, 0}));
    check(std::abs(workbench.view_height(2) - workbench.view_height(1)) < 1e-9);       // Wider shows more at the sides,
    check(std::abs(workbench.view_height(0.5) - 2 * workbench.view_height(1)) < 1e-6); // and narrower above and below.

    check_succeeds(workbench, {ResetCamera{}});
    check(workbench.camera() == first && workbench.revision() == 1);
    check_succeeds(workbench, {ZoomCamera{0.5}});
    check(close(eye(workbench), center + GfVec3d(0, 0, distance / 2)));
    // However far it goes, it can come back, and what it looks at is not clipped.
    for (const double factor : {1e-9, 1e9}) {
        for (int i = 0; i < 100; ++i) check_succeeds(workbench, {ZoomCamera{factor}});
        const auto range = workbench.camera().GetClippingRange();
        check(range.GetMin() > 0 && range.GetMin() < range.GetMax() && std::abs(shown(workbench, center)[2]) < 1);
    }
    for (const double wrong : {0., -1., std::numeric_limits<double>::quiet_NaN()})
        check_refused(workbench, {ZoomCamera{wrong}});
    check_refused(workbench, {OrbitCamera{std::numeric_limits<double>::infinity(), 0}});
    check_refused(workbench, {PanCamera{0, std::numeric_limits<double>::quiet_NaN()}});

    // Another stage starts anew.
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.camera() == first);
}

void frames(const std::string& fixture) {
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    const auto first = workbench.camera();
    check_succeeds(workbench, {OrbitCamera{20, 10}});
    const auto before = direction(workbench);
    check_succeeds(workbench, {SetTime{48}});
    check_succeeds(workbench, {SelectPrims{{object}}});
    check_succeeds(workbench, {FrameSelection{}});
    // The object, where it is at this time, is in the middle and fills most of the view.
    check(same_place(shown(workbench, {0.5, 0.2, 0}), {0, 0, 0}) && close(direction(workbench), before));
    check(workbench.view_height(1) > 0.4 && workbench.view_height(1) < 0.8);
    check_succeeds(workbench, {SelectPrims{{object, ground}}});
    check_succeeds(workbench, {FrameSelection{}});
    check(workbench.view_height(1) > 6);

    // Neither draws anything.
    check_succeeds(workbench, {SelectPrims{{SdfPath("/World/Materials")}}});
    check_refused(workbench, {FrameSelection{}});
    const auto stage = workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    stage->GetPrimAtPath(object).SetActive(false);
    check_succeeds(workbench, {SelectPrims{{object}}});
    check_refused(workbench, {FrameSelection{}});

    check_succeeds(workbench, {SelectPrims{}});
    check_succeeds(workbench, {FrameSelection{}});
    check(close(direction(workbench), before) && workbench.view_height(1) > 6);
    check_succeeds(workbench, {OpenStage{fixture}});
    check_succeeds(workbench, {ZoomCamera{3}});
    check_succeeds(workbench, {FrameSelection{}});
    check(workbench.camera() == first);

    // A stage without anything to see can still be navigated.
    const auto empty = SdfLayer::CreateAnonymous("empty.usda");
    check_succeeds(workbench, {OpenStage{empty->GetIdentifier()}});
    check_succeeds(workbench, {FrameSelection{}});
    check_succeeds(workbench, {OrbitCamera{10, 10}});
    check(std::isfinite(workbench.view_height(1)) && workbench.view_height(1) > 0);
}

void toggles_the_framed_view(const std::string& fixture) {
    Workbench workbench;
    check_refused(workbench, {ToggleFramedView{}});
    check_succeeds(workbench, {OpenStage{fixture}});
    check(!workbench.has_former_view());
    check_refused(workbench, {ToggleFramedView{}});
    // There and back, with the lens.
    check_succeeds(workbench, {SetFieldOfView{35}});
    check_succeeds(workbench, {OrbitCamera{20, 10}});
    check_succeeds(workbench, {SelectPrims{{object}}});
    const auto before = workbench.camera();
    check_succeeds(workbench, {FrameSelection{}});
    const auto framed = workbench.camera();
    check(framed != before && workbench.has_former_view());
    check_succeeds(workbench, {ToggleFramedView{}});
    check(workbench.camera() == before);
    check_succeeds(workbench, {ToggleFramedView{}});
    check(workbench.camera() == framed);
    // Movements since then belong to the view that it leaves.
    check_succeeds(workbench, {OrbitCamera{5, 0}});
    const auto moved = workbench.camera();
    check_succeeds(workbench, {ToggleFramedView{}});
    check(workbench.camera() == before);
    check_succeeds(workbench, {ToggleFramedView{}});
    check(workbench.camera() == moved);
    // A framing that is refused keeps the view to return to.
    check_succeeds(workbench, {SelectPrims{{SdfPath("/World/Materials")}}});
    check_refused(workbench, {FrameSelection{}});
    check_succeeds(workbench, {ToggleFramedView{}});
    check(workbench.camera() == before);
    // A reset can be taken back too.
    check_succeeds(workbench, {ResetCamera{}});
    check(workbench.camera() != before);
    check_succeeds(workbench, {ToggleFramedView{}});
    check(workbench.camera() == before);
    // A ratio that was locked since holds.
    check_succeeds(workbench, {LockAspect{2}});
    check_succeeds(workbench, {ToggleFramedView{}});
    check(std::abs(workbench.camera().GetAspectRatio() - 2) < 1e-6);
    check_succeeds(workbench, {LockAspect{}});

    // Between a camera prim and the free camera, also after the stage was opened anew.
    const SdfPath camera("/Camera");
    check_succeeds(workbench, {OpenStage{fixture, camera}});
    check(!workbench.has_former_view());
    check_succeeds(workbench, {FrameSelection{}});
    const auto free = workbench.camera();
    check(workbench.scene_camera().IsEmpty());
    check_succeeds(workbench, {ReopenStage{}});
    check_succeeds(workbench, {ToggleFramedView{}});
    check(workbench.scene_camera() == camera);
    check_succeeds(workbench, {ToggleFramedView{}});
    check(workbench.scene_camera().IsEmpty() && workbench.camera() == free);
    // Not to a camera prim that is gone.
    const auto stage = workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    stage->GetPrimAtPath(camera).SetActive(false);
    workbench.settle();
    check(!workbench.has_former_view());
    check_refused(workbench, {ToggleFramedView{}});
    check(workbench.camera() == free);
}

// Every point stays where the camera prim showed it when a free camera takes over.
void takes_over(Workbench& workbench, std::source_location where = std::source_location::current()) {
    const std::array<GfVec3d, 4> points{GfVec3d(0, 0, 0), {0.5, 0, 0}, {0, 0.5, 0}, {0, 0, 0.5}};
    std::vector<GfVec3d> before;
    for (const auto& point : points) before.push_back(shown(workbench, point));
    check_succeeds(workbench, {OrbitCamera{}}, where);
    check(workbench.scene_camera().IsEmpty(), where);
    for (std::size_t i = 0; i < points.size(); ++i) check(same_place(shown(workbench, points[i]), before[i]), where);
}

void looks_through_scene_cameras(const std::string& fixture) {
    const SdfPath camera("/Camera");
    Workbench workbench;
    for (const char* wrong : {"/Nothing", "/World"}) {
        const auto failed = workbench.execute({OpenStage{fixture, SdfPath(wrong)}});
        check(failed.outcome == Outcome::failed && !workbench.stage());
        check(failed.diagnostics.front().message.find(wrong) != std::string::npos);
    }
    check_succeeds(workbench, {OpenStage{fixture, camera}});
    check(workbench.scene_camera() == camera && close(eye(workbench), {0, 0, 10}));
    const auto first = workbench.camera();
    check(std::abs(workbench.view_height(1) - 2) < 1e-6);
    takes_over(workbench);
    // It is orthographic, so a zoom scales what it shows.
    check_succeeds(workbench, {ZoomCamera{0.5}});
    check(std::abs(workbench.view_height(1) - 1) < 1e-6 && same_place(shown(workbench, {0.5, 0, 0}), {1, 0, 0}));
    for (int i = 0; i < 100; ++i) check_succeeds(workbench, {ZoomCamera{1e-9}});
    check_succeeds(workbench, {FrameSelection{}});
    check(std::abs(workbench.view_height(1) - std::sqrt(6 * 6 + 3.4 * 3.4 + 1)) < 1e-4);
    check(std::abs(shown(workbench, {0, 0, 0})[2]) < 1 && std::abs(shown(workbench, {0, -3, -1})[2]) < 1);
    check_succeeds(workbench, {ResetCamera{}});
    check(workbench.scene_camera() == camera && workbench.camera() == first);

    // A camera that goes away is replaced, and a reset does not bring it back.
    const auto stage = workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    stage->GetPrimAtPath(camera).SetActive(false);
    workbench.settle();
    check(workbench.scene_camera().IsEmpty() && workbench.take_diagnostics().size() == 1);
    check_succeeds(workbench, {ResetCamera{}});
    check(workbench.scene_camera().IsEmpty() && close(direction(workbench), {0, 0, -1}));

    // Turned in every direction, scaled, off center and animated, on a stage where Z is up.
    const auto layer = SdfLayer::CreateAnonymous("cameras.usda");
    check(layer->ImportFromString(R"(#usda 1.0
(
    upAxis = "Z"
)
def Cube "Cube"
{
}
def Camera "Tilted"
{
    float horizontalAperture = 24
    float verticalAperture = 18
    float horizontalApertureOffset = 3
    float focalLength = 35
    float focusDistance = 4
    double3 xformOp:translate.timeSamples = { 0: (3, -8, 5), 10: (4, -9, 6) }
    float3 xformOp:rotateXYZ = (60, 15, 25)
    float3 xformOp:scale = (2, 2, 2)
    uniform token[] xformOpOrder = ["xformOp:translate", "xformOp:rotateXYZ", "xformOp:scale"]
}
def Camera "Down"
{
    double3 xformOp:translate = (0, 0, 9)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
)"));
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier(), SdfPath("/Tilted")}});
    check_succeeds(workbench, {SetTime{10}});
    check(close(eye(workbench), {4, -9, 6}));
    const GfVec3d focus = eye(workbench) + direction(workbench) * 4;
    takes_over(workbench);
    check_succeeds(workbench, {OrbitCamera{50, 20}});
    check(std::abs((eye(workbench) - focus).GetLength() - 4) < 1e-5);
    check_succeeds(workbench, {FrameSelection{}});
    check(same_place(shown(workbench, {0, 0, 0}), {0, 0, 0})); // In the middle, although the prim's aperture is not.
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier(), SdfPath("/Down")}});
    takes_over(workbench);

    // The free camera stands upright there too, and turns around the vertical.
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check(close(direction(workbench), {0, 1, 0}) && shown(workbench, {0, 0, 1})[1] > 0);
    check_succeeds(workbench, {OrbitCamera{90, 0}});
    check(close(direction(workbench), {1, 0, 0}) && shown(workbench, {0, 0, 1})[1] > 0);
}

void adjusts_the_free_camera(const std::string& fixture) {
    Workbench workbench;
    check_refused(workbench, {SetFieldOfView{}});
    check_refused(workbench, {SetClipping{}});
    check_succeeds(workbench, {OpenStage{fixture}});
    const auto fov = [&] { return workbench.camera().GetFieldOfView(GfCamera::FOVVertical); };
    const auto planes = [&] { return workbench.camera().GetClippingRange(); };
    const auto first = workbench.camera();
    check(std::abs(fov() - 60) < 1e-4);

    // Another lens does not move the camera.
    const auto height = workbench.view_height(1);
    check_succeeds(workbench, {SetFieldOfView{30}});
    check(std::abs(fov() - 30) < 1e-4 && close(eye(workbench), first.GetTransform().ExtractTranslation()));
    check(std::abs(workbench.view_height(1) / height -
                   std::tan(GfDegreesToRadians(15.)) / std::tan(GfDegreesToRadians(30.))) < 1e-5);
    // It stays after a reset, which frames the stage with it, and for the next stage.
    check_succeeds(workbench, {ResetCamera{}});
    check(std::abs(fov() - 30) < 1e-4 && eye(workbench)[2] > first.GetTransform().ExtractTranslation()[2]);
    check_succeeds(workbench, {OpenStage{fixture}});
    check(std::abs(fov() - 30) < 1e-4);
    for (const double wrong : {0., -1., 180., std::numeric_limits<double>::quiet_NaN()})
        check_refused(workbench, {SetFieldOfView{wrong}});
    for (const double limit : {least_fov, greatest_fov}) {
        check_succeeds(workbench, {SetFieldOfView{limit}});
        check_succeeds(workbench, {ResetCamera{}});
        check(std::abs(fov() - limit) < 1e-3 && std::isfinite(eye(workbench)[2]));
    }
    check_succeeds(workbench, {SetFieldOfView{}});
    check_succeeds(workbench, {ResetCamera{}});
    check(workbench.camera() == first);

    // Given planes hold wherever the camera goes, and the other one gives way.
    const auto computed = planes();
    check_succeeds(workbench, {SetClipping{{.near_plane = 2.5}}});
    check(planes() == GfRange1f(2.5f, computed.GetMax()));
    check_succeeds(workbench, {ZoomCamera{3}});
    check(planes().GetMin() == 2.5f && planes().GetMax() > computed.GetMax());
    check_succeeds(workbench, {ResetCamera{}});
    check_succeeds(workbench, {SetClipping{{.near_plane = 1e7}}});
    check(planes().GetMin() == 1e7f && planes().GetMax() > 1e7f);
    check_succeeds(workbench, {SetClipping{{.far_plane = 0.01}}});
    check(planes().GetMin() > 0 && planes().GetMin() < 0.01f && planes().GetMax() == 0.01f);
    check_succeeds(workbench, {SetClipping{{.automatic = false}}});
    check(planes() == GfRange1f(1, 2'000'000));
    const Clipping both{false, 0.5, 20};
    check_succeeds(workbench, {SetClipping{both}});
    check(planes() == GfRange1f(0.5f, 20));
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    for (const Clipping& wrong : {Clipping{.near_plane = 0},
                                  {.near_plane = -1},
                                  {.far_plane = nan},
                                  {.far_plane = 1e13},
                                  {.near_plane = 5, .far_plane = 5},
                                  {.near_plane = 6, .far_plane = 5},
                                  {.near_plane = 1e6, .far_plane = 1e6 + 1e-3}}) // The same as floats.
        check_refused(workbench, {SetClipping{wrong}});
    check(workbench.display().clipping == both);

    // A camera prim keeps its own planes until a free camera takes over, which an adjustment also asks for.
    check_succeeds(workbench, {OpenStage{fixture, SdfPath("/Camera")}});
    const auto prim = workbench.camera();
    check(prim.GetClippingRange() != GfRange1f(0.5f, 20));
    check_refused(workbench, {SetFieldOfView{40}}); // It is orthographic.
    check(workbench.scene_camera() == SdfPath("/Camera"));
    check_succeeds(workbench, {SetClipping{both}});
    check(workbench.scene_camera().IsEmpty() && planes() == GfRange1f(0.5f, 20));
    check(close(eye(workbench), prim.GetTransform().ExtractTranslation())); // From where the planes count.

    const auto layer = SdfLayer::CreateAnonymous("lens.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Cube "Cube"
{
}
def Camera "Wide"
{
    float horizontalAperture = 40
    float verticalAperture = 20
    float verticalApertureOffset = 2
    float focalLength = 10
    double3 xformOp:translate = (0, 0, 9)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
)"));
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier(), SdfPath("/Wide")}});
    check(std::abs(fov() - 90) < 1e-4);
    check_succeeds(workbench, {SetFieldOfView{40}});
    const auto camera = workbench.camera();
    check(workbench.scene_camera().IsEmpty() && std::abs(fov() - 40) < 1e-4 && close(eye(workbench), {0, 0, 9}));
    check(camera.GetAspectRatio() == 2 && camera.GetVerticalApertureOffset() == 2); // The rest of the lens stays.
}

void locks_the_aspect_ratio(const std::string& fixture) {
    Workbench workbench;
    check_refused(workbench, {LockAspect{2}});
    check_succeeds(workbench, {OpenStage{fixture}});
    const auto first = workbench.camera();
    const auto mask = [&] { return workbench.display().guides.mask; };
    check(!workbench.camera_aspect());

    // The view is as high as before, and a full mask shows the ratio.
    check_succeeds(workbench, {LockAspect{2}});
    check(workbench.camera_aspect() == 2. && workbench.camera().GetAspectRatio() == 2);
    check(std::abs(workbench.camera().GetFieldOfView(GfCamera::FOVVertical) - 60) < 1e-4);
    check(workbench.camera().GetTransform() == first.GetTransform() && mask() == CameraMask::full);
    // It stays for other lenses, after a reset, which then frames the stage in it, and for the next stage.
    check_succeeds(workbench, {SetFieldOfView{40}});
    check(workbench.camera().GetAspectRatio() == 2);
    check_succeeds(workbench, {SetFieldOfView{}});
    check_succeeds(workbench, {LockAspect{0.5}});
    check_succeeds(workbench, {ResetCamera{}});
    check(workbench.camera().GetAspectRatio() == 0.5f && eye(workbench)[2] > first.GetTransform()[3][2]);
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.camera().GetAspectRatio() == 0.5f && workbench.camera_aspect() == 0.5);
    for (const double wrong : {0., -1., 0.001, 101., std::numeric_limits<double>::quiet_NaN()})
        check_refused(workbench, {LockAspect{wrong}});
    // A mask that was chosen stays, and unlocking keeps the lens until the next reset.
    CameraGuides guides{CameraMask::partial, true, true, false};
    check_succeeds(workbench, {ShowCameraGuides{guides}});
    check_succeeds(workbench, {LockAspect{0.5}});
    check(workbench.display().guides == guides);
    const auto locked = workbench.camera();
    check_succeeds(workbench, {LockAspect{}});
    check(!workbench.camera_aspect() && workbench.camera() == locked && workbench.display().guides == guides);
    check_succeeds(workbench, {ResetCamera{}});
    check(workbench.camera() == first);

    // A camera prim has its own ratio, which a free camera that takes over from it keeps.
    const auto layer = SdfLayer::CreateAnonymous("ratio.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Cube "Cube"
{
}
def Camera "Wide"
{
    float horizontalAperture = 40
    float verticalAperture = 10
}
def Camera "Broken"
{
    float verticalAperture = 0
}
)"));
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier(), SdfPath("/Wide")}});
    check(workbench.camera_aspect() == 4.);
    check_succeeds(workbench, {OrbitCamera{5, 0}});
    check(!workbench.camera_aspect() && workbench.camera().GetAspectRatio() == 4); // Not locked.
    check_succeeds(workbench, {LockAspect{2}});
    check_succeeds(workbench, {UseCamera{SdfPath("/Wide")}});
    check(workbench.camera_aspect() == 4. && workbench.display().aspect == 2.);
    check_succeeds(workbench, {OrbitCamera{5, 0}});
    check(workbench.camera_aspect() == 4. && workbench.camera().GetAspectRatio() == 4);
    check_succeeds(workbench, {UseCamera{SdfPath("/Broken")}});
    check(!workbench.camera_aspect());
}

void chooses_cameras() {
    const auto layer = SdfLayer::CreateAnonymous("cameras.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Camera "First"
{
    double3 xformOp:translate = (1, 2, 30)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Xform "Source"
{
    def Camera "Second" { }
}
def "Instance" (
    instanceable = true
    references = </Source>
)
{
}
class "Class"
{
    def Camera "Abstract" { }
}
def Camera "Off" (active = false) { }
over Camera "Undefined" { }
def Cube "Cube" { }
)"));
    const SdfPath first("/First"), second("/Source/Second"), cube("/Cube"), in_instance("/Instance/Second");
    Workbench workbench;
    check_refused(workbench, {UseCamera{first}});
    check_refused(workbench, {UseCamera{}});
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto cameras = workbench.cameras();
    check(*cameras == SdfPathVector{first, second});

    check_succeeds(workbench, {UseCamera{first}});
    check(workbench.scene_camera() == first && close(eye(workbench), {1, 2, 30}));
    for (const auto& wrong : {cube, SdfPath("/Nothing"), SdfPath("/Off")}) check_refused(workbench, {UseCamera{wrong}});
    // The free camera takes over from the same view, and without a camera prim it stays.
    const auto at = shown(workbench, {0.5, 0.5, 0});
    for (int i = 0; i < 2; ++i) {
        check_succeeds(workbench, {UseCamera{}});
        check(workbench.scene_camera().IsEmpty() && same_place(shown(workbench, {0.5, 0.5, 0}), at));
    }
    // One in an instance is not listed, but can be selected and used.
    check_succeeds(workbench, {UseCamera{in_instance}});
    check(workbench.scene_camera() == in_instance && close(eye(workbench), {0, 0, 0}));
    // The stage opened with the free camera, so that is where a reset leads.
    check_succeeds(workbench, {ResetCamera{}});
    check(workbench.scene_camera().IsEmpty());

    const auto selects = [&](const SdfPathVector& paths) {
        check_succeeds(workbench, {SelectPrims{paths}});
        return workbench.selected_camera();
    };
    check(selects({}).IsEmpty() && selects({cube}).IsEmpty() && selects({first, second}).IsEmpty());
    check(selects({second}) == second && selects({in_instance}) == in_instance);

    // They are found again only after prims came or went.
    const auto stage = workbench.stage();
    check_succeeds(workbench, {SetTime{3}});
    UsdGeomCube(stage->GetPrimAtPath(cube)).GetSizeAttr().Set(4.0);
    workbench.settle();
    check(workbench.cameras() == cameras);
    const auto third = UsdGeomCamera::Define(stage, SdfPath("/Third")).GetPath();
    workbench.settle();
    check(*workbench.cameras() == SdfPathVector{first, second, third});
    check_succeeds(workbench, {OpenStage{SdfLayer::CreateAnonymous("none.usda")->GetIdentifier()}});
    check(workbench.cameras()->empty() && workbench.selected_camera().IsEmpty());
}

void shows_the_stage_as_asked() {
    const auto layer = SdfLayer::CreateAnonymous("display.usda");
    check(layer->ImportFromString(R"(#usda 1.0
(
    startTimeCode = 0
    endTimeCode = 10
)
def Cube "Turned"
{
    double size = 2
    double3 xformOp:translate.timeSamples = { 0: (0, 0, 0), 10: (10, 0, 0) }
    double xformOp:rotateZ = 45
    uniform token[] xformOpOrder = ["xformOp:translate", "xformOp:rotateZ"]
}
def Cube "Guide"
{
    uniform token purpose = "guide"
    double3 xformOp:translate = (0, 100, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Scope "Nothing" { }
)"));
    const SdfPath turned("/Turned"), guide("/Guide");
    Workbench workbench;
    check(workbench.display() == DisplaySettings{} && workbench.selection_boxes().empty());
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    const auto revision = workbench.revision();

    // Framing and measuring take in what is drawn. The camera only moves when it is asked to.
    const auto before = workbench.camera().GetTransform();
    const auto radius = workbench.stage_bounds().radius;
    check(radius < 3);
    check_succeeds(workbench, {SelectPrims{{guide}}});
    check_refused(workbench, {FrameSelection{}});
    check(workbench.selection_boxes().empty());
    const Purposes all{true, true, true};
    check_succeeds(workbench, {ShowPurposes{all}});
    check(workbench.stage_bounds().radius > 50 && workbench.camera().GetTransform() == before);
    check(workbench.selection_boxes().size() == 2);
    check_succeeds(workbench, {FrameSelection{}});
    check(same_place(shown(workbench, {0, 100, 0}), {0, 0, 0}));
    check_succeeds(workbench, {ShowPurposes{}});
    check(std::abs(workbench.stage_bounds().radius - radius) < 1e-6 && workbench.selection_boxes().empty());

    // Two boxes around the selection: along the stage's axes, and along the prim's.
    check_succeeds(workbench, {SelectPrims{{turned}}});
    const auto boxes = workbench.selection_boxes();
    const auto diagonal = std::sqrt(2.0);
    check(boxes.size() == 2 && close(boxes[0].ComputeAlignedRange().GetMax(), {diagonal, diagonal, 1}));
    check(close(boxes[1].GetRange().GetSize(), {2, 2, 2}) &&
          close(boxes[1].GetMatrix().TransformDir(GfVec3d(1, 0, 0)), {diagonal / 2, diagonal / 2, 0}));
    check_succeeds(workbench, {ShowBoundingBoxes{{.oriented = false}}});
    check(workbench.selection_boxes() == std::vector{boxes[0]});
    check_succeeds(workbench, {ShowBoundingBoxes{{.aligned = false}}});
    check(workbench.selection_boxes() == std::vector{boxes[1]});
    check_succeeds(workbench, {ShowBoundingBoxes{{.shown = false}}});
    check(workbench.selection_boxes().empty());
    check_succeeds(workbench, {ShowBoundingBoxes{}});
    // They follow the time, the stage and the selection, but are gone while time passes.
    const auto right = [&] { return workbench.selection_boxes().at(0).ComputeAlignedRange().GetMax()[0]; };
    check_succeeds(workbench, {SetTime{5}});
    check(std::abs(right() - 5 - diagonal) < 1e-6);
    UsdGeomCube(workbench.stage()->GetPrimAtPath(turned)).GetSizeAttr().Set(4.0);
    workbench.settle();
    check(std::abs(right() - 5 - 2 * diagonal) < 1e-6);
    check_succeeds(workbench, {SetPlaying{true}});
    check(workbench.selection_boxes().empty());
    check_succeeds(workbench, {ShowBoundingBoxes{{.during_playback = true}}});
    check(workbench.selection_boxes().size() == 2);
    check_succeeds(workbench, {SetPlaying{false}});
    for (const auto& paths : {SdfPathVector{}, SdfPathVector{SdfPath("/Nothing")}}) {
        check_succeeds(workbench, {SelectPrims{paths}});
        check(workbench.selection_boxes().empty());
    }

    // The settings are the person's, not the stage's: they change no revision, and the next stage keeps them.
    check_succeeds(workbench, {SetShading{Shading::geometry_flat}});
    check_succeeds(workbench, {SetComplexity{Complexity::high}});
    check_succeeds(workbench, {ShowPurposes{all}});
    check_succeeds(workbench, {SetLights{{false, true, true, false}}});
    check_succeeds(workbench, {SetBackground{Background::white}});
    check_succeeds(workbench, {ShowHeadsUp{{.gpu = true}}});
    const DisplaySettings expected{
        Shading::geometry_flat,    Complexity::high,  all,          {false, true, true, false},
        {.during_playback = true}, Background::white, {.gpu = true}};
    check(workbench.display() == expected && workbench.revision() == revision + 1); // The edit above.
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});
    check(workbench.display() == expected);
    check(refinement(Complexity::low) == 1 && refinement(Complexity::very_high) > refinement(Complexity::high));
    check(TfErrorMark().IsClean());
}

void counts_subtrees() {
    const auto layer = SdfLayer::CreateAnonymous("counts.usda");
    check(layer->ImportFromString(R"(#usda 1.0
(
    startTimeCode = 0
    endTimeCode = 10
)
def Xform "Group"
{
    def Mesh "Two"
    {
        int[] faceVertexCounts.timeSamples = { 0: [3, 3], 10: [3] }
        int[] faceVertexIndices.timeSamples = { 0: [0, 1, 2, 2, 1, 3], 10: [0, 1, 2] }
        point3f[] points = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0), (9, 9, 9)]
    }
    def "Plain"
    {
        def BasisCurves "Hair"
        {
            int[] curveVertexCounts = [4, 7]
        }
    }
    def Mesh "Off" (
        active = false
    )
    {
    }
    over "Undefined"
    {
    }
}
class Mesh "Shared"
{
    int[] faceVertexCounts = [3]
    int[] faceVertexIndices = [0, 1, 2]
}
def "First" (
    instanceable = true
    references = </Instanced>
)
{
}
def "Instanced"
{
    def Mesh "Inside" (
        inherits = </Shared>
    )
    {
    }
}
def Mesh "Broken"
{
    int[] faceVertexCounts = [3]
    int[] faceVertexIndices = [-5, 2147483647, -5]
}
def Mesh "Incomplete"
{
    int[] faceVertexCounts = [3]
}
)"));
    const SdfPath group("/Group"), two("/Group/Two");
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{layer->GetIdentifier()}});

    // Without a selection, the whole stage. An instance hides what it shares.
    const auto all = workbench.subtree_counts();
    const std::map<std::string, std::size_t> types{{"", 3}, {"BasisCurves", 1}, {"Mesh", 4}, {"Xform", 1}};
    check(all->prims == 9 && all->types == types && all->curve_points == 11);
    check(all->vertices == 4 + 3 + 2 && all->faces == 2 + 1 + 1 && all->animated);
    check(workbench.subtree_counts() == all);
    check_succeeds(workbench, {SelectPrims{{SdfPath::AbsoluteRootPath()}}});
    check(*workbench.subtree_counts() == *all);

    // Each prim once, also if one of its ancestors is selected too.
    check_succeeds(workbench, {SelectPrims{{two, group, SdfPath("/First/Inside")}}});
    auto counts = workbench.subtree_counts();
    check(counts->prims == 5 && counts->vertices == 7 && counts->faces == 3 && counts->curve_points == 11);

    // They follow the time only if they depend on it and it does not pass, and the stage.
    check_succeeds(workbench, {SelectPrims{{two}}});
    check(workbench.subtree_counts()->vertices == 4);
    check_succeeds(workbench, {SetPlaying{true}});
    check_succeeds(workbench, {SetTime{10}});
    check(workbench.subtree_counts()->time == 0 && workbench.subtree_counts()->vertices == 4);
    check_succeeds(workbench, {SetPlaying{false}});
    check(workbench.subtree_counts()->time == 10 && workbench.subtree_counts()->vertices == 3);
    check_succeeds(workbench, {SelectPrims{{SdfPath("/Broken")}}});
    counts = workbench.subtree_counts();
    check(!counts->animated && counts->vertices == 2);
    check_succeeds(workbench, {SetTime{0}});
    check(workbench.subtree_counts() == counts);
    workbench.stage()->DefinePrim(SdfPath("/Broken/New"));
    workbench.settle();
    check(workbench.subtree_counts()->prims == 2);
    workbench.stage()->GetPrimAtPath(SdfPath("/Broken")).SetActive(false);
    workbench.settle();
    check(workbench.subtree_counts()->prims == 0 && TfErrorMark().IsClean());
}

void controls_the_renderer(const std::string& fixture) {
    Workbench workbench;
    const TfToken depth("depth"), flag("flag"), whole("whole"), real("real"), text("text");
    const std::string bad = "bad";
    check_succeeds(workbench, {OpenStage{fixture}});
    for (const Command& command : {Command(ShowOutput{}), Command(UseRenderer{TfToken("first")}),
                                   Command(SetRendererSettings{}), Command(PauseRenderer{}), Command(StopRenderer{})})
        check_refused(workbench, {command});
    FakeRenderer renderer;
    workbench.use(&renderer);
    const auto revision = workbench.revision();

    check_succeeds(workbench, {ShowOutput{depth}});
    check_refused(workbench, {ShowOutput{TfToken("normal")}});
    check(workbench.display().output == depth);
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.display().output == depth); // As the other settings of the view.
    check_succeeds(workbench, {ShowOutput{}});
    check(workbench.display() == DisplaySettings{});

    const auto value = [&](std::size_t i) { return renderer.all[i].value; };
    check_succeeds(workbench,
                   {SetRendererSettings{{{flag, true}, {whole, 8}, {real, 2.5f}, {text, std::string("x")}}}});
    check(value(0) == SettingValue(true) && value(1) == SettingValue(8) && value(2) == SettingValue(2.5f) &&
          value(3) == SettingValue(std::string("x")));
    // One that is wrong leaves all as they were, whether the workbench or the renderer finds out.
    const auto before = renderer.all;
    check_refused(workbench, {SetRendererSettings{{{flag, false}, {TfToken("other"), 1}}}});
    check_refused(workbench, {SetRendererSettings{{{flag, false}, {whole, 1.5f}}}});
    check_refused(workbench, {SetRendererSettings{{{flag, false}, {real, std::numeric_limits<float>::infinity()}}}});
    check(renderer.all == before);
    const auto failed =
        workbench.execute({SetRendererSettings{{{flag, false}, {flag, true}, {whole, 1}, {text, bad}}}});
    check(failed.outcome == Outcome::failed && failed.diagnostics.size() == 1 && renderer.all == before);

    check_succeeds(workbench, {PauseRenderer{true}});
    check_succeeds(workbench, {PauseRenderer{true}});
    check(renderer.is_paused);
    check_succeeds(workbench, {PauseRenderer{false}});
    check_succeeds(workbench, {StopRenderer{true}});
    check(!renderer.is_paused && renderer.is_stopped);
    check_succeeds(workbench, {StopRenderer{false}});
    renderer.obeys = false;
    check(workbench.execute({PauseRenderer{true}}).outcome == Outcome::failed);
    check(workbench.execute({StopRenderer{true}}).outcome == Outcome::failed);
    renderer.background = false;
    check_refused(workbench, {PauseRenderer{true}});
    check_refused(workbench, {StopRenderer{true}});
    check(!renderer.is_paused && !renderer.is_stopped);

    // Another renderer has other settings and outputs.
    const TfToken first("first"), second("second");
    check_succeeds(workbench, {ShowOutput{depth}});
    check_refused(workbench, {UseRenderer{}});
    check_refused(workbench, {UseRenderer{TfToken("other")}});
    const auto broken = workbench.execute({UseRenderer{TfToken("broken")}});
    check(broken.outcome == Outcome::failed && broken.diagnostics.size() == 1);
    check_succeeds(workbench, {UseRenderer{first}}); // It is in use already.
    check(renderer.current == first && renderer.all == before && workbench.display().output == depth);
    check_succeeds(workbench, {UseRenderer{second}});
    check(renderer.current == second && workbench.display() == DisplaySettings{});
    check_refused(workbench, {ShowOutput{depth}});
    check_refused(workbench, {SetRendererSettings{{{flag, false}}}});
    check_succeeds(workbench, {OpenStage{fixture}});
    check(renderer.current == second);
    check_succeeds(workbench, {UseRenderer{first}});
    check(renderer.all == before && workbench.display() == DisplaySettings{});
    check(workbench.revision() == revision + 2); // The stages that were opened.
}

void sets_debug_flags(const std::string& fixture) {
    const auto flag = [](const std::string& name) {
        const auto flags = debug_flags();
        const auto found = std::ranges::find(flags, name, &DebugFlag::name);
        check(found != flags.end());
        return *found;
    };
    Workbench workbench;
    check_succeeds(workbench, {SetDebugFlag{"USD_CHANGES", false}}); // Needs no stage.
    check_succeeds(workbench, {OpenStage{fixture}});
    const auto revision = workbench.revision();
    const auto before = debug_flags();
    check(std::ranges::is_sorted(before, {}, &DebugFlag::name));
    check(!flag("USD_CHANGES").on && !flag("USD_CHANGES").description.empty());
    check_succeeds(workbench, {SetDebugFlag{"USD_CHANGES"}});
    check(flag("USD_CHANGES").on);
    auto expected = before;
    std::ranges::find(expected, "USD_CHANGES", &DebugFlag::name)->on = true;
    check(debug_flags() == expected); // Only that one.
    for (const char* wrong : {"", "NO_SUCH_FLAG", "USD_*", "-USD_CHANGES"})
        check_refused(workbench, {SetDebugFlag{wrong}});
    check(debug_flags() == expected);
    check_succeeds(workbench, {SetDebugFlag{"USD_CHANGES", false}});
    check(debug_flags() == before && workbench.revision() == revision);
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("Usage: workbench_test <tests/fixtures/flat_shapes.usda>");
        declares_commands();
        opens(argv[1]);
        reopens();
        reloads_layers();
        loads_payloads();
        switches_variants();
        masks_the_population();
        reports_composition_errors();
        selects(argv[1]);
        picks();
        follows_changes(argv[1]);
        shows_and_edits_visibility();
        shows_only_some_prims();
        activates_prims();
        changes_draw_modes();
        expands_to_a_depth();
        uses_display_names();
        keeps_what_did_not_change(argv[1]);
        agrees_with_a_new_reading();
        keeps_bounds_in_parts();
        browses(argv[1]);
        searches(argv[1]);
        shows_what_usdview_shows();
        inspects(argv[1]);
        summarizes_values();
        explains_composition();
        shows_kinds_of_prims();
        slices();
        lists_values();
        passes_time(argv[1]);
        steps_through_frames(argv[1]);
        limits_playback(argv[1]);
        moves_the_camera(argv[1]);
        frames(argv[1]);
        toggles_the_framed_view(argv[1]);
        adjusts_the_free_camera(argv[1]);
        locks_the_aspect_ratio(argv[1]);
        looks_through_scene_cameras(argv[1]);
        chooses_cameras();
        shows_the_stage_as_asked();
        counts_subtrees();
        controls_the_renderer(argv[1]);
        sets_debug_flags(argv[1]);
        std::cout << "Workbench test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
