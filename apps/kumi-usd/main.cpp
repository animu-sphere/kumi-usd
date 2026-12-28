// Composition root. A USD stage that a Hydra renderer draws, shown through a Kumihimo external texture in a Win32
// window, all on the Vulkan device that OpenUSD's Hgi created. The state is the workbench's; the UI only shows it and
// requests commands.
#include "frame_report.hpp"
#include "viewport.hpp"
#include <agent/connection.hpp>
#include <automation/agent.hpp>
#include <automation/command_text.hpp>
#include <automation/command_trace.hpp>
#include <automation/json_line.hpp>
#include <hgi_vulkan/device.hpp>
#include <inspection/observer.hpp>
#include <ui/agent_panel.hpp>
#include <ui/camera_frame.hpp>
#include <ui/camera_input.hpp>
#include <ui/camera_panel.hpp>
#include <ui/debug_flags_dialog.hpp>
#include <ui/dispatch.hpp>
#include <ui/heads_up.hpp>
#include <ui/inspector_panel.hpp>
#include <ui/pick_input.hpp>
#include <ui/prim_panel.hpp>
#include <ui/property_panel.hpp>
#include <ui/renderer_dialog.hpp>
#include <ui/scene_panel.hpp>
#include <ui/timeline_panel.hpp>
#include <ui/view_menu.hpp>
#include <win32/file_dialog.hpp>
#include <win32/image_output.hpp>
#include <win32/presenter.hpp>
#include <win32/window.hpp>
#include <workbench/workbench.hpp>
#include <kumihimo/agent_rpc/mcp.hpp>
#include <kumihimo/default_fonts/font_roles.hpp>
#include <kumihimo/fonts_builtin/builtin_font_shaper.hpp>
#include <kumihimo/style/widget_tokens.hpp>
#include <kumihimo/ui/runtime.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/getenv.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/imaging/hgi/hgi.h>
#include <pxr/imaging/hio/image.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace kumiusd;
using kumiusd::ui::take;
namespace authoring = kumihimo::authoring;

namespace {

// What the status bar shows: the presentation path, CPU times and GPU times.
using Status = std::array<kumihimo::Signal<std::string>, 3>;

using Origin = inspection::LoggedDiagnostic::Source; // Of a message.
using workbench::Source;                             // Of a command.

// Executes a command that must succeed, such as one that the command line asked for.
void require(workbench::Workbench& workbench, workbench::Command command, Source source = Source::test,
             inspection::DiagnosticLog* log = nullptr) {
    const auto id = workbench::id(command);
    const auto result = workbench.execute({std::move(command), {}, source});
    for (const auto& [severity, message] : result.diagnostics)
        if (log)
            log->add({.source = Origin::command,
                      .command = id,
                      .severity = severity,
                      .message = message,
                      .revision = result.revision});
    std::string message;
    for (const auto& diagnostic : result.diagnostics) message += (message.empty() ? "" : "\n  ") + diagnostic.message;
    if (result.outcome != workbench::Outcome::succeeded) throw std::runtime_error(message);
    if (!message.empty()) std::cerr << message << '\n';
}

workbench::Workbench open_workbench(workbench::OpenStage command, inspection::DiagnosticLog& log,
                                    std::optional<automation::TraceRecorder>& recorder) {
    workbench::Workbench result;
    if (recorder) recorder->record(result);
    require(result, std::move(command), Source::command_line, &log);
    require(result, workbench::SetPlaying{true}, Source::command_line);
    return result;
}

// OpenUSD takes paths as UTF-8, whatever the system's code page.
std::string utf8(const wchar_t* text) {
    std::string result(std::size_t(WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), int(result.size()), nullptr, nullptr);
    result.pop_back(); // The terminator.
    return result;
}

std::filesystem::path path_of(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

// One line that says what went wrong. Empty if nothing did. The console gets every diagnostic in full.
std::string summarize(const std::vector<usd::Diagnostic>& diagnostics) {
    if (diagnostics.empty()) return {};
    // A failure ends with what could not be done, after the reasons.
    const bool failed = diagnostics.back().severity == usd::Diagnostic::Severity::error;
    const auto& first = failed ? diagnostics.back() : diagnostics.front();
    auto text = workbench::one_line(first.message);
    if (diagnostics.size() > 1)
        text += failed ? ": " + workbench::one_line(diagnostics.front().message)
                       : " (and " + std::to_string(diagnostics.size() - 1) + " more on the console)";
    return text;
}

struct Options {
    std::string stage;
    pxr::SdfPath camera;     // Empty for a free camera that frames the stage.
    bool payloads = true;    // Whether to load them, also for stages that the File menu opens.
    pxr::SdfPathVector mask; // The only prims to include. Empty for all.
    pxr::TfToken renderer = hydra::storm();
    bool renderer_given = false; // Rather than that default.
    bool smoke = false;
    std::filesystem::path splats; // For the smoke test: a directory with splat files of each format.
    // A benchmark run writes its raw samples to this file and its last image beside it, as .ppm.
    std::filesystem::path benchmark;
    std::filesystem::path interaction_benchmark; // Also writes raw samples, of operating the panels.
    std::string agents;                   // The name at which agents can connect from the start. Empty for no agents.
    std::filesystem::path trace;          // Where to record the commands.
    std::filesystem::path repeat;         // Such a record, to repeat before anything else.
    std::filesystem::path pick_benchmark; // And of picking and highlighting in the view.
    std::filesystem::path scene_test;     // Where the scene test writes what it saw.
    pxr::SdfPath subject;                 // The prim that it works with,
    std::string variant_set, variant;     // and the variant that it selects there.
    int viewport_width = 1280, viewport_height = 720, frames = 300;
    bool vsync = true;
};

std::filesystem::path executable_directory() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
    return std::filesystem::path(path).parent_path();
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(file), {}};
    if (!file) throw std::runtime_error("Cannot read " + path.filename().string());
    return text;
}

authoring::LoadedView load_view(const char* file) {
    return take(authoring::Runtime::load_view(read_file(executable_directory() / "views" / file), file));
}

constexpr VkExtent2D initial_size{1280, 840}; // Of the window's content, without a display scale.

// The items of the Show menu.
struct PrimKindItem {
    const char *name, *label;
    bool workbench::PrimKinds::* shown;
};
constexpr std::array prim_kinds{
    PrimKindItem{"inactive", "Show inactive prims", &workbench::PrimKinds::inactive},
    PrimKindItem{"prototypes", "Show prototype prims", &workbench::PrimKinds::prototypes},
    PrimKindItem{"undefined", "Show undefined prims", &workbench::PrimKinds::undefined},
    PrimKindItem{"abstract", "Show abstract prims", &workbench::PrimKinds::abstract},
};

// What the renderer needs to know of the workbench's settings.
hydra::DrawMode draw_mode(workbench::Shading shading) {
    using workbench::Shading;
    switch (shading) {
        case Shading::wireframe:
            return hydra::DrawMode::wireframe;
        case Shading::wireframe_on_surface:
            return hydra::DrawMode::wireframe_on_surface;
        case Shading::smooth:
            break;
        case Shading::flat:
            return hydra::DrawMode::flat;
        case Shading::points:
            return hydra::DrawMode::points;
        case Shading::geometry:
            return hydra::DrawMode::geometry;
        case Shading::geometry_smooth:
            return hydra::DrawMode::geometry_smooth;
        case Shading::geometry_flat:
            return hydra::DrawMode::geometry_flat;
    }
    return hydra::DrawMode::smooth;
}

hydra::Display display_of(const workbench::Workbench& workbench) {
    const auto& settings = workbench.display();
    return {.mode = draw_mode(settings.shading),
            .complexity = workbench::refinement(settings.complexity),
            .guides = settings.purposes.guide,
            .proxies = settings.purposes.proxy,
            .renders = settings.purposes.render,
            .scene_lights = settings.lights.scene,
            .camera_light = settings.lights.camera,
            .dome_light = settings.lights.dome,
            .dome_visible = settings.lights.dome_visible,
            .background = workbench::color(settings.background),
            .boxes = workbench.selection_boxes(),
            .output = settings.output};
}

hydra::View view_of(const workbench::Workbench& workbench) {
    const auto& prim = workbench.scene_camera();
    // Hydra does not know a camera in an instance by its path there.
    const bool known = !prim.IsEmpty() && !workbench.stage()->GetPrimAtPath(prim).IsInstanceProxy();
    return {workbench.camera(), known ? prim : pxr::SdfPath()};
}

class Application : public inspection::Host {
public:
    explicit Application(const Options& options)
        : recorder(options.trace.empty() ? std::nullopt : std::make_optional<automation::TraceRecorder>(options.trace)),
          payloads(options.payloads),
          workbench(open_workbench({options.stage, options.camera, options.payloads, options.mask}, log, recorder)),
          window(L"KumiUSD", initial_size.width, initial_size.height),
          device{hgi.instance(), hgi.physical_device(), hgi.device(), hgi.graphics_queue(),
                 hgi.graphics_queue_family()},
          renderer(options.renderer.GetString()), rendered(workbench.stage()),
          viewport(hgi, device, rendered, options.renderer),
          presenter(device, window.handle(), executable_directory() / "shaders", fonts, options.vsync) {
        kumihimo::set_font_roles(theme, take(kumihimo::default_fonts::register_default_fonts(fonts)));
        runtime.emplace(authoring::RuntimeOptions{.viewport = {1280, 840}, // Resized by frame().
                                                  .text = &fonts,
                                                  .theme = &theme,
                                                  .composes_from_state = true});
        workbench.use(&viewport);
        // It is in use already. This records it.
        require(workbench, workbench::UseRenderer{options.renderer}, Source::command_line, &log);
        open_menu = runtime->state("open-menu", std::string());
        open_prim_menu = runtime->state("open-prim-menu", std::string());
        for (std::size_t i = 0; i < hud.size(); ++i) hud[i] = runtime->state("hud-" + std::to_string(i), std::string());
        figures.hgi = hgi.hgi().GetAPIName().GetString();
        follow_renderer();
        message = runtime->state("message", std::string());
        status.emplace(Status{runtime->state("status-path", std::string("Path: not measured yet")),
                              runtime->state("status-cpu", std::string("CPU ms: not measured yet")),
                              runtime->state("status-gpu", std::string("GPU ms: not measured yet"))});
        prims.emplace(*runtime, load_view("prims.kumihimo"),
                      [this](workbench::Command command) { requested.push_back(std::move(command)); });
        properties.emplace(*runtime, load_view("properties.kumihimo"),
                           [this](workbench::Command command) { requested.push_back(std::move(command)); });
        inspector.emplace(*runtime, load_view("inspector.kumihimo"),
                          [this](workbench::Command command) { requested.push_back(std::move(command)); });
        timeline.emplace(*runtime, load_view("timeline.kumihimo"),
                         [this](workbench::Command command) { requested.push_back(std::move(command)); });
        camera_frame.emplace(*runtime);
        camera_panel.emplace(*runtime, load_view("camera_panel.kumihimo"),
                             [this](workbench::Command command) { requested.push_back(std::move(command)); });
        view_menu.emplace(
            *runtime, load_view("view_menu.kumihimo"),
            [this](workbench::Command command) { requested.push_back(std::move(command)); },
            [this](ui::ViewMenu::ImageRequest wanted) { image_request = wanted; },
            [this](authoring::Change& change) { renderer_dialog->open(change, workbench); }, camera_panel->open());
        renderer_dialog.emplace(*runtime, load_view("renderer_dialog.kumihimo"), viewport,
                                [this](workbench::Command command) { requested.push_back(std::move(command)); });
        debug_flags.emplace(*runtime, load_view("debug_flags.kumihimo"),
                            [this](workbench::Command command) { requested.push_back(std::move(command)); });
        scene.emplace(*runtime, load_view("scene.kumihimo"));
        camera_input.emplace(*runtime, "viewport",
                             [this](workbench::Command command) { requested.push_back(std::move(command)); });
        pick_input.emplace(
            *runtime, "viewport", [this] { return viewport.can_pick(); },
            [this](double x, double y) { return pick(x, y); },
            [this](workbench::Command command) { requested.push_back(std::move(command)); });
        agent_panel.emplace(*runtime, load_view("agent.kumihimo"),
                            [this](std::uint64_t id, bool approved) { decisions.emplace_back(id, approved); });
        listening = runtime->state("listening", false);
        if (!options.agents.empty()) agents_name = options.agents;
        if (recorder) recorder->record(agent);
        agent.show_with([this](const workbench::Command& command, const workbench::Result& result) {
            show_result(command, result.diagnostics);
            show_executed(true);
        });
        auto view = load_view("window.kumihimo");
        top_height = runtime->state("top_height", 440.f);
        view.bind("top_height", *top_height);
        view.bind("prims_width", runtime->state("prims_width", 520.f));
        view.bind("properties_width", runtime->state("properties_width", 600.f));
        const auto command = [&](const char* id, const char* label, std::function<void(authoring::Change&)> run,
                                 authoring::Value<bool> enabled = true) {
            view.command(id, take(runtime->command(
                                 authoring::Command(id, label).enabled(std::move(enabled)).run(std::move(run)))));
        };
        // Those in the menus, whose shortcuts request them too. Each closes the menu it was chosen from.
        const auto item = [&](const char* id, const char* label, std::function<void()> run,
                              authoring::Value<bool> enabled = true) {
            const auto close_and_run = [this, run = std::move(run)](authoring::Change& change) {
                change.set(*open_menu, std::string());
                change.set(*open_prim_menu, std::string());
                run();
            };
            command(id, label, close_and_run, std::move(enabled));
        };
        item("stage.open", "Open", [this] { choosing = true; });
        item("stage.reopen", "Reopen Stage", [this] { requested.push_back(workbench::ReopenStage{}); });
        item("stage.reload", "Reload All Layers", [this] { requested.push_back(workbench::ReloadLayers{}); });
        loadable = runtime->state("loadable", workbench.selection_loadable());
        const auto load = [this](bool loaded) {
            requested.push_back(workbench::LoadPrims{workbench.selection(), loaded});
        };
        item("prims.load", "Load", [load] { load(true); }, *loadable);
        item("prims.unload", "Unload", [load] { load(false); }, *loadable);
        visibility_set = runtime->state("visibility-set", workbench.selection_has_session_visibility());
        item(
            "prims.remove_visibility", "Remove Session Visibility",
            [this] {
                requested.push_back(workbench::SetVisibility{workbench.selection(), workbench::Visibility::from_files});
            },
            *visibility_set);
        item("app.quit", "Quit", [this] { window.close(); });
        // Opens the menu, or closes it while it is open.
        const auto menu = [&](const char* id, const char* label, const char* key, Text& open) {
            command(id, label, [this, &open, key](authoring::Change& change) {
                const auto next = open->read() == key ? std::string() : std::string(key);
                view_menu->close(change);
                for (auto* bar : {&open_menu, &open_prim_menu}) change.set(**bar, bar == &open ? next : std::string());
            });
        };
        menu("menu.file", "File menu", "file", open_menu);
        menu("menu.edit", "Edit menu", "edit", open_menu);
        menu("menu.window", "Window menu", "window", open_menu);
        command("window.debug_flags", "Debug Flags", [this](authoring::Change& change) {
            change.set(*open_menu, std::string());
            debug_flags->open(change);
        });
        command("window.scene", "Hydra Scene Debugger", [this](authoring::Change& change) {
            change.set(*open_menu, std::string());
            // Beside the scene alone it cannot be seen, so there this only makes sure that it is.
            if (!viewer_only->read() || !scene->open().read()) scene->toggle(change);
            change.set(*viewer_only, false);
        });
        // A person's own view of the window, like the sizes of its panes, so it is no command of the workbench.
        viewer_only = runtime->state("viewer-only", false);
        view.bind("viewer_only", *viewer_only);
        command("window.viewer", "Toggle Viewer-Only Mode", [this](authoring::Change& change) {
            change.set(*open_menu, std::string());
            change.set(*open_prim_menu, std::string());
            view_menu->close(change);
            change.set(*viewer_only, !viewer_only->read());
        });
        view.bind("scene_open", scene->open());
        menu("menu.agent", "Agent menu", "agent", open_menu);
        item("agent.listen", "Let Agents Connect", [this] { switch_listening = true; });
        view.bind("listening", *listening);
        menu("menu.show", "Show menu", "show", open_prim_menu);
        view.value("open_menu", *open_menu).value("open_prim_menu", *open_prim_menu);
        // Each shows or hides one kind of prims.
        for (std::size_t i = 0; i < prim_kinds.size(); ++i) {
            const auto& [name, label, shown] = prim_kinds[i];
            kinds_shown[i] = runtime->state(std::string("shows-") + name, workbench.prim_kinds().*shown);
            view.bind(std::string(name) + "_shown", *kinds_shown[i]);
            item((std::string("prims.show_") + name).c_str(), label, [this, shown = shown] {
                auto kinds = workbench.prim_kinds();
                kinds.*shown = !(kinds.*shown);
                requested.push_back(workbench::ShowPrimKinds{kinds});
            });
        }
        prim_info = runtime->state("prim-info", std::string());
        view.value("message", *message);
        scene_view.emplace(load_view("viewport.kumihimo"));
        scene_view->value("prim_info", *prim_info);
        scene_view->value("hud_renderer", *hud[0]).value("hud_view", *hud[1]);
        scene_view->value("hud_figures", *hud[2]).value("hud_subtree", *hud[3]);
        scene_view->element("camera_guides", [this] { return camera_frame->compose(); });
        scene_view->element("camera_panel", [this] { return camera_panel->compose(); });
        scene_view->element("view_menu", [this] { return view_menu->compose(); });
        view.element("view", [this] { return take(scene_view->compose()); });
        view.value("path", (*status)[0]).value("cpu", (*status)[1]).value("gpu", (*status)[2]);
        view.element("prims", [this] { return prims->compose(); });
        view.element("properties", [this] { return properties->compose(); });
        view.element("inspector", [this] { return inspector->compose(); });
        view.element("timeline", [this] { return timeline->compose(); });
        view.element("agent", [this] { return agent_panel->compose(); });
        view.element("renderer_dialog", [this] { return renderer_dialog->compose(); });
        view.element("debug_flags", [this] { return debug_flags->compose(); });
        view.element("scene", [this] { return scene->compose(); });
        take(runtime->mount(view));
        prims->show(workbench);
        properties->show(workbench);
        inspector->show(workbench);
        timeline->show(workbench);
        view_menu->show(workbench);
        show_prim_kinds();
        window.ignores_user = options.smoke || !options.scene_test.empty();
        window.redraw = [this] { frame(); };
        show_title();
        if (!options.agents.empty()) listen(true);
    }

    void dispatch_input() {
        for (const auto& event : window.take_input()) {
            if (timeline->handle(event)) {
                execute_requested();
                continue;
            }
            const auto update = ui::dispatch(*runtime, event);
            camera_input->handle(event, update, workbench);
            pick_input->handle(event, update, workbench);
            view_menu->handle(event, update, workbench);
            if (const auto* key = std::get_if<kumihimo::KeyDown>(&event.data))
                if (const auto* command = shortcut(*key, update))
                    changed |= take(runtime->invoke(command, {}, kumihimo::CommandSource::keyboard)).replaced;
            changed |= update.replaced;
            for (const auto& problem : update.diagnostics) std::cerr << problem.message << '\n';
            execute_requested(); // Before the next event, which may depend on the new state.
            decide_for_agents();
            if (const auto* move = std::get_if<kumihimo::PointerMove>(&event.data))
                window.show_resizing(ui::resizes_column(*runtime, move->position));
        }
        if (std::exchange(choosing, false)) {
            blocked = true;
            frame(); // Without the menu, because nothing else presents while the dialog is open.
            if (const auto path = choose_stage()) {
                const auto name = path->u8string();
                requested.push_back(
                    workbench::OpenStage{.path = std::string(name.begin(), name.end()), .payloads = payloads});
                execute_requested();
            }
        }
        if (const auto wanted = std::exchange(image_request, std::nullopt)) take_image(*wanted);
    }

    // Copies or saves the image in the view, as it is without what the UI shows over it.
    void take_image(ui::ViewMenu::ImageRequest wanted) {
        blocked = true;
        settle();
        if (changed) frame(); // The latest state, and without the menu, which would stay beside the dialog.
        try {
            const auto image = viewport.read();
            if (!image) throw std::runtime_error("The view has no image yet");
            if (wanted == ui::ViewMenu::ImageRequest::copy)
                copy_image(*image);
            else if (const auto path = choose_image(suggested_image()))
                win32::save_image(*image, *path);
            show_diagnostics({}, Origin::application);
        } catch (const std::runtime_error& error) {
            show_diagnostics({{usd::Diagnostic::Severity::error, error.what()}}, Origin::application);
        }
    }

    // Beside the stage, and as usdview names it: by the stage, the camera and the time.
    std::filesystem::path suggested_image() const {
        const auto layer = workbench.stage()->GetRootLayer();
        std::array<char, 32> frame{};
        std::snprintf(frame.data(), frame.size(), "_%04.0f.png", std::trunc(workbench.time()));
        const auto camera = workbench.scene_camera().GetName();
        auto name = path_of(layer->GetDisplayName()).stem();
        name += path_of((camera.empty() ? "" : "_" + camera) + frame.data());
        return path_of(layer->GetRealPath()).parent_path().make_preferred() / name;
    }

    // The command that a key requests, as in usdview, or null. The menus in window.kumihimo show these keys.
    static const char* shortcut(const kumihimo::KeyDown& key, const authoring::RuntimeUpdate& update) {
        using kumihimo::Key;
        if (key.repeat || update.consumed) return nullptr;
        constexpr kumihimo::Modifiers control{.control = true}, both{.shift = true, .control = true};
        if (key.modifiers == control && key.key == Key::o) return "stage.open";
        if (key.modifiers == control && key.key == Key::q) return "app.quit";
        if (key.modifiers == control && key.key == Key::r) return "stage.reload";
        if (key.modifiers == both && key.key == Key::r) return "stage.reopen";
        if (key.modifiers == kumihimo::Modifiers{} && key.key == Key::f11) return "window.viewer";
        // A text field takes it as a letter.
        if (key.modifiers == kumihimo::Modifiers{.shift = true} && key.key == Key::i && !update.claimed)
            return "pick.info";
        // A focused control takes Space for itself.
        if (key.modifiers == kumihimo::Modifiers{} && key.key == Key::space && !update.claimed)
            return "playback.toggle";
        return nullptr;
    }

    // Lets the user choose a stage, starting beside the current one.
    std::optional<std::filesystem::path> ask_for_stage() const {
        return win32::choose_file(
            window.handle(), L"Stages", usd::stage_extensions(),
            path_of(workbench.stage()->GetRootLayer()->GetRealPath()).parent_path().make_preferred());
    }

    void show_title() {
        window.set_title(path_of(workbench.stage()->GetRootLayer()->GetDisplayName()).wstring() + L" - KumiUSD");
    }

    // Prints diagnostics, keeps them to be observed, and shows them until the next command.
    void show_diagnostics(const std::vector<usd::Diagnostic>& diagnostics, Origin source,
                          std::string_view command = {}) {
        for (const auto& diagnostic : diagnostics) std::cerr << diagnostic.message << '\n';
        keep(diagnostics, source, command);
        const auto text = summarize(diagnostics);
        if (message->read() == text) return;
        take(runtime->update([&](authoring::Change& change) { change.set(*message, text); }));
        changed = true;
    }

    // Executes the commands that the UI requested, and shows the resulting state.
    void execute_requested() {
        const bool any = !requested.empty();
        for (const auto& command : std::exchange(requested, {})) {
            const auto result = workbench.execute({command, {}, Source::person});
            show_result(command, result.diagnostics);
        }
        show_executed(any);
    }

    // Shows what a command that has just run said, and what is new after it.
    void show_result(const workbench::Command& command, std::vector<usd::Diagnostic> diagnostics) {
        const bool slow = workbench::kind(command) != workbench::Kind::view_state;
        for (auto& diagnostic : workbench.take_diagnostics()) diagnostics.push_back(std::move(diagnostic));
        show_diagnostics(diagnostics, Origin::command, workbench::id(command));
        blocked |= slow;
        if (slow) show_title();
        changed = true;
    }

    // ---- Agents --------------------------------------------------------------------------------------------------

    // Lets agents connect, or ends that. What they may do stays as a person chose it.
    void listen(bool now) {
        connection.reset();
        if (now) {
            try {
                // A posted message ends the wait of window.poll(), and also reaches a window that waits by itself.
                connection.emplace(*runtime, agent, agents_name,
                                   [window = window.handle()] { PostMessageW(window, WM_NULL, 0, 0); });
            } catch (const std::runtime_error& error) {
                show_diagnostics({{usd::Diagnostic::Severity::error, error.what()}}, Origin::application);
            }
        }
        take(runtime->update([&](authoring::Change& change) { change.set(*listening, connection.has_value()); }));
        changed = true;
        show_agents();
    }

    // Carries out what a person chose in the window about agents.
    void decide_for_agents() {
        if (std::exchange(switch_listening, false)) listen(!connection);
        if (const auto chosen = agent_panel->chosen()) workbench.grant(*chosen);
        for (const auto& [id, approved] : std::exchange(decisions, {}))
            if (std::ranges::find(agent.waiting(), id, &automation::Agent::Waiting::id) != agent.waiting().end())
                agent.decide(id, approved);
        show_agents();
    }

    // Answers an agent that asked for something. Call when the workbench is settled, between frames.
    void answer_agents() {
        if (!connection) return;
        try {
            if (connection->answer()) show_agents();
        } catch (const std::exception& error) { // The agent was told that its request failed.
            show_diagnostics({{usd::Diagnostic::Severity::error, error.what()}}, Origin::application);
            show_agents();
        }
    }

    void show_agents() {
        std::optional<ui::AgentPanel::Request> next;
        if (const auto& waiting = agent.waiting(); !waiting.empty()) {
            const auto& [id, asked, arguments] = waiting.front();
            next = {id, std::string(workbench::id(asked.command)), workbench::kind(asked.command), arguments,
                    waiting.size() - 1};
        }
        changed |= agent_panel->show(connection ? agents_name : std::string(), workbench.permissions(), next);
    }

    // Shows the state after commands, or after input that may have requested none.
    void show_executed(bool any) {
        follow_renderer();
        changed |= prims->show(workbench);
        changed |= renderer_dialog->show(workbench);
        changed |= debug_flags->show();
        look_into_hydra(false);                // What a person chose in it. What Hydra changed comes with the frames.
        changed |= view_menu->show(workbench); // Also when it opens, which requests no command.
        changed |= camera_panel->show(workbench);
        if (any) {
            show_editable();
            show_prim_kinds();
            show_time();
            show_heads_up();
        } else {
            changed |= inspector->show(workbench); // Another of its tabs may be chosen, which requests no command.
        }
    }

    // Takes in that another instance of a renderer draws from now on: of another one, or for another stage.
    void follow_renderer() {
        if (viewport.instances() == std::exchange(renderer_instance, viewport.instances())) return;
        renderer = viewport.id().GetString();
        highlighted.clear();
        reports_timings = true;
        renderer_frame = 0;
        // The frames so far are of the former one.
        shown_frame.reset();
        renders = {};
        last_completed.reset();
        report.clear();
        last_played.reset();
        figures = {.renderer = hydra::display_name(viewport.id()), .hgi = figures.hgi};
        blocked = changed = true;
    }

    // Repeats recorded commands, starting with the same stage at the given place, and tells what went otherwise.
    std::vector<automation::Difference> repeat(const std::vector<automation::TraceEntry>& entries,
                                               const std::string& stage) {
        auto differences = automation::repeat(entries, workbench, stage, [this](const automation::TraceEntry& entry) {
            // The renderer takes another stage with a frame, and starts anew with it.
            if (workbench::kind(entry.request.command) == workbench::Kind::external_access) frame();
        });
        std::vector<usd::Diagnostic> told;
        for (const auto& [entry, what] : differences)
            told.push_back({usd::Diagnostic::Severity::warning,
                            "Repeated command " + std::to_string(entry + 1) + ", " +
                                std::string(workbench::id(entries[entry].request.command)) + ": " + what});
        for (auto& diagnostic : workbench.take_diagnostics()) told.push_back(std::move(diagnostic));
        show_diagnostics(told, Origin::application);
        show_title();
        show_executed(true);
        blocked = changed = true;
        return differences;
    }

    // Takes in what changed on the stage since the last frame.
    void settle() {
        const auto before = workbench.revision();
        workbench.settle();
        if (workbench.revision() != before) {
            changed = true;
            show_editable();
        }
        changed |= prims->show(workbench);
        changed |= view_menu->show(workbench);
        changed |= camera_panel->show(workbench);
        // While time passes, the values follow it at a pace that can be read and leaves the frames their time.
        if (!workbench.animating() || std::chrono::steady_clock::now() - time_shown >= std::chrono::milliseconds(100))
            show_time();
        show_heads_up();
        if (const auto diagnostics = workbench.take_diagnostics(); !diagnostics.empty())
            show_diagnostics(diagnostics, Origin::stage);
    }

    // Enables the menu items that change the selected prims, or disables them.
    void show_editable() {
        const bool can_load = workbench.selection_loadable();
        const bool has_visibility = workbench.selection_has_session_visibility();
        if (loadable->read() == can_load && visibility_set->read() == has_visibility) return;
        take(runtime->update([&](authoring::Change& change) {
            change.set(*loadable, can_load);
            change.set(*visibility_set, has_visibility);
        }));
        changed = true;
    }

    // Checks the menu items of the kinds of prims that the tree shows.
    void show_prim_kinds() {
        const auto shown = [&](std::size_t i) { return workbench.prim_kinds().*prim_kinds[i].shown; };
        bool same = true;
        for (std::size_t i = 0; i < prim_kinds.size(); ++i) same &= kinds_shown[i]->read() == shown(i);
        if (same) return;
        take(runtime->update([&](authoring::Change& change) {
            for (std::size_t i = 0; i < prim_kinds.size(); ++i) change.set(*kinds_shown[i], shown(i));
        }));
        changed = true;
    }

    // What the last frame shows at a position in the viewport, from 0 to 1.
    std::optional<workbench::Hit> pick(double x, double y) {
        if (workbench.stage() != rendered) return {}; // The frame is of another stage.
        auto hit = viewport.pick(x, y);
        if (!hit) return {};
        return workbench::Hit{std::move(hit->prim), std::move(hit->instancers)};
    }

    // Tells about the prim under the pointer. Call after a frame, whose image it reads.
    void show_prim_info() {
        std::string text;
        for (const auto& line : pick_input->under_pointer(workbench)) text += (text.empty() ? "" : "\n") + line;
        if (prim_info->read() == text) return;
        take(runtime->update([&](authoring::Change& change) { change.set(*prim_info, text); }));
        changed = true;
    }

    // Highlights the selected prims, except while time passes, as usdview does at first. The stage's root is not
    // highlighted either. For renderers other than Storm, OpenUSD reads the IDs of every highlighted image back and
    // uploads another image, which is slow enough to disturb a moving camera, so the highlight waits until it rests.
    void highlight_selection() {
        pxr::SdfPathVector paths;
        if (!workbench.animating()) paths = workbench.selection();
        std::erase(paths, pxr::SdfPath::AbsoluteRootPath());
        const auto view = view_of(workbench);
        const bool moved = std::exchange(highlighted_view, view) != view;
        highlight_waits = moved && !paths.empty() && renderer != hydra::storm();
        if (highlight_waits) paths.clear();
        // A change of the stage can replace a prim, whose highlight is lost then.
        const bool replaced = !paths.empty() && highlighted_revision != workbench.revision();
        if (paths == highlighted && !replaced) return;
        viewport.highlight(paths);
        highlighted = std::move(paths);
        highlighted_revision = workbench.revision();
    }

    // Shows in the scene debugger what the last frame changed in Hydra. While time passes, that waits as show_time() does.
    void show_scene() {
        const auto now = std::chrono::steady_clock::now();
        if (workbench.animating() && now - scene_shown < std::chrono::milliseconds(100)) return;
        look_into_hydra(true);
        scene_shown = now;
    }
    // Until a frame has shown a change of the stage, Hydra still refers to prims that may be gone.
    void look_into_hydra(bool follow) {
        if (shown_frame && shown_frame->revision == workbench.revision()) changed |= scene->show(follow);
    }

    // Shows what the workbench has and what was last measured over the view.
    void show_heads_up() {
        auto text = ui::heads_up(workbench, figures);
        if (text == hud_shown) return;
        hud_shown = std::move(text);
        take(runtime->update([&](authoring::Change& change) {
            change.set(*hud[0], hud_shown.renderer);
            change.set(*hud[1], hud_shown.view);
            change.set(*hud[2], hud_shown.figures);
            change.set(*hud[3], hud_shown.subtree);
        }));
        changed = true;
    }

    // Shows what depends on the time.
    void show_time() {
        changed |= properties->show(workbench);
        changed |= inspector->show(workbench);
        changed |= timeline->show(workbench);
        time_shown = std::chrono::steady_clock::now();
    }

    // Presents one frame. False when the window has no area to show it in.
    bool frame(win32::Capture* capture = nullptr) {
        if (workbench.stage() != rendered) {
            rendered = workbench.stage();
            viewport.open(rendered);
        }
        follow_renderer();
        highlight_selection();
        const auto started = presenter.begin();
        if (!started) {
            last_played.reset();
            return false;
        }
        // The render time belongs to the same frame as the timings: the last one in this slot.
        auto& render = renders[started->slot];
        if (presenter.completed() && render) report.add(*presenter.completed(), *render);
        last_completed = std::exchange(render, std::nullopt);
        const auto scale = window.scale();
        const auto extent = presenter.extent();
        const kumihimo::Size logical{float(extent.width) / scale, float(extent.height) / scale};
        if (runtime->viewport() != logical) take(runtime->resize(logical));

        request = viewport_request(scale);
        figures.width = request.extent.width;
        figures.height = request.extent.height;
        show_heads_up();
        camera_frame->show(workbench, request.content.size); // With the image that it belongs to.
        if (request.visible) {
            const auto image =
                viewport.render(presenter, *started, {request.extent.width, request.extent.height},
                                pxr::UsdTimeCode(workbench.time()), view_of(workbench), display_of(workbench));
            take(runtime->bind_external_textures({{"viewport", image, request.extent}}));
            render = {viewport.cpu_render(), new_renderer_timings()};
        }
        presenter.end(runtime->frame(), logical, scale, capture);
        if (request.visible) {
            const auto id = presenter.counters().frames;
            render->frame = id;
            const bool same = shown_frame && shown_frame->revision == workbench.revision();
            shown_frame = {id,
                           workbench.revision(),
                           workbench.time(),
                           same ? shown_frame->first : id,
                           viewport.rests(),
                           request.extent.width,
                           request.extent.height};
        }
        // Only between two frames of one playback, which no dialog or opening of a stage came between.
        const auto now = std::chrono::steady_clock::now();
        if (workbench.animating() && last_played)
            report.add_interval(std::chrono::duration<double, std::milli>(now - *last_played).count());
        last_played = workbench.animating() ? std::optional(now) : std::nullopt;
        changed = request.visible && (!viewport.rests() || highlight_waits);
        return true;
    }

    // Shows the medians of the frames since the last call. The next frame presents them.
    void show_report() {
        const auto times = report.describe();
        const auto statistics = viewport.statistics();
        const auto path = describe_path(renderer, RendererTransfers::read(statistics));
        reports_timings = RendererTimings::read(statistics).has_value();
        figures.render = report.hydra();
        figures.interval = report.interval();
        figures.gpu_span = report.gpu_producer();
        figures.gpu_renderer = report.gpu_renderer();
        const auto use = renderer_use(statistics);
        figures.memory.reset();
        if (use.memory) figures.memory = {*use.memory, use.primvars, use.topology, use.shaders, use.textures};
        figures.samples = use.samples;
        show_heads_up();
        take(runtime->update([&](authoring::Change& change) {
            change.set((*status)[0], path);
            change.set((*status)[1], times[0]);
            change.set((*status)[2], times[1]);
        }));
        report.clear();
    }

    void run() {
        auto last = std::chrono::steady_clock::now(), reported = last;
        while (!window.closed()) {
            const bool moving = workbench.animating() && !window.minimized();
            window.poll(!moving && !changed); // An idle window sleeps until a message arrives.
            dispatch_input();
            settle();
            answer_agents();
            const auto now = std::chrono::steady_clock::now();
            // The time does not catch up on a dialog or on the opening of a stage.
            if (std::exchange(blocked, false))
                last_played.reset();
            else if (moving)
                workbench.advance(std::chrono::duration<double>(now - last).count());
            last = now;
            changed |= window.take_exposed();
            // Seldom, because new text is a glyph upload, and only with a frame that is drawn anyway, so that the
            // report does not keep an idle window awake.
            if ((moving || changed) && report.frames() && now - reported >= std::chrono::milliseconds(500)) {
                show_report();
                reported = now;
            }
            if ((moving || changed) && !window.closed() && !frame()) changed = false; // Shown again by WM_SIZE.
            show_prim_info();
            show_scene();
            report_errors();
            if (recorder && recorder->failed() && !std::exchange(recording_failed, true))
                show_diagnostics({{usd::Diagnostic::Severity::error, "The commands are not recorded any more"}},
                                 Origin::application);
        }
    }

    // Prints and keeps the errors of OpenUSD and the graphics API since the last call.
    void report_errors() {
        std::vector<usd::Diagnostic> errors;
        for (auto& error : hgi.take_errors()) {
            std::cerr << error << '\n';
            errors.push_back({usd::Diagnostic::Severity::error, std::move(error)});
        }
        keep(errors, Origin::graphics);
    }

    void keep(const std::vector<usd::Diagnostic>& diagnostics, Origin source, std::string_view command = {}) {
        for (const auto& [severity, text] : diagnostics)
            log.add({.source = source,
                     .command = command,
                     .severity = severity,
                     .message = text,
                     .revision = workbench.revision(),
                     .frame = presenter.counters().frames});
    }

    inspection::Observed<inspection::Frame> last_frame() const override {
        if (shown_frame) return *shown_frame;
        return inspection::Unavailable{Why::unmeasured, "No frame has shown the stage yet"};
    }

    inspection::Observed<inspection::Presentation> presentation() const override {
        const auto statistics = viewport.statistics();
        const auto& counters = presenter.counters();
        return inspection::Presentation{.renderer = renderer,
                                        .hgi = figures.hgi,
                                        .transfers = observe_transfers(statistics),
                                        .ui_copies = viewport.copies().count,
                                        .ui_copied_bytes = viewport.copies().bytes,
                                        .frames = counters.frames,
                                        .swapchains = counters.swapchains,
                                        .glyph_uploads = counters.glyph_uploads,
                                        .readbacks = counters.capture_readbacks,
                                        .timings = observe_timings(),
                                        .memory = observe_memory(statistics)};
    }

    // Declared in construction order: each object is destroyed before what it borrows.
    hgi_vulkan::Device hgi;
    inspection::DiagnosticLog log;                     // Of everything that was told to a person.
    std::optional<automation::TraceRecorder> recorder; // If the commands are to be recorded.
    bool payloads;                                     // Whether opening a stage loads them.
    workbench::Workbench workbench;
    win32::Window window;
    win32::VulkanDevice device;
    kumihimo::BuiltinFontShaper fonts;
    std::string renderer;         // The plugin ID of the viewport's.
    pxr::UsdStageRefPtr rendered; // What the viewport has. Follows the workbench's stage with the next frame.
    Viewport viewport;
    win32::Presenter presenter;
    kumihimo::Theme theme = kumihimo::dark_theme();
    std::optional<authoring::Runtime> runtime;
    using Text = std::optional<kumihimo::Signal<std::string>>;
    std::optional<kumihimo::Signal<bool>> viewer_only; // Whether the window leaves out the panels around the scene.
    std::optional<authoring::LoadedView> scene_view;
    Text open_menu, open_prim_menu;                 // The key of each menu bar's open menu; empty while all are closed.
    std::optional<kumihimo::Signal<bool>> loadable; // Whether a selected prim is.
    std::optional<kumihimo::Signal<bool>> visibility_set; // Whether the session says something about a selected prim's.
    std::array<std::optional<kumihimo::Signal<bool>>, prim_kinds.size()> kinds_shown;
    std::optional<ui::PrimPanel> prims;
    std::optional<ui::PropertyPanel> properties;
    std::optional<ui::InspectorPanel> inspector;
    std::optional<ui::TimelinePanel> timeline;
    std::optional<ui::CameraInput> camera_input;
    std::optional<ui::PickInput> pick_input;
    std::optional<ui::ViewMenu> view_menu;
    std::optional<ui::CameraFrame> camera_frame;
    std::optional<ui::CameraPanel> camera_panel;
    std::optional<ui::RendererDialog> renderer_dialog;
    std::optional<ui::DebugFlagsDialog> debug_flags;
    std::optional<ui::ScenePanel> scene;
    std::chrono::steady_clock::time_point scene_shown; // When it last took in what Hydra changed.
    Text prim_info;                                    // About the prim under the pointer, by lines.
    std::optional<kumihimo::Signal<float>> top_height; // Of the panes with the prim tree and the viewport.
    pxr::SdfPathVector highlighted;                    // What the viewport highlights, since this revision.
    workbench::Revision highlighted_revision = 0;
    std::optional<hydra::View> highlighted_view; // Of the last frame.
    bool highlight_waits = false;                // For the next frame.
    std::chrono::steady_clock::time_point time_shown;
    std::vector<workbench::Command> requested; // By the UI, not executed yet.
    std::function<std::optional<std::filesystem::path>()> choose_stage = [this] { return ask_for_stage(); };
    std::function<std::optional<std::filesystem::path>(const std::filesystem::path&)> choose_image =
        [this](const std::filesystem::path& suggestion) {
            return win32::choose_image_file(window.handle(), suggestion);
        };
    std::function<void(const win32::Capture&)> copy_image = [this](const win32::Capture& image) {
        win32::copy_image(image, window.handle());
    };
    bool choosing = false;                                   // The user asked to open a stage.
    std::optional<ui::ViewMenu::ImageRequest> image_request; // And for the image in the view.
    bool blocked = false;                                    // Something held up the main loop since the last frame.
    std::array<Text, 4> hud;                                 // In the order of ui::HeadsUpText.
    ui::HeadsUpText hud_shown;
    ui::RenderFigures figures;                                        // As last reported.
    std::optional<std::chrono::steady_clock::time_point> last_played; // When the last frame was shown, while playing.
    Text message;                                                     // What went wrong last.
    std::optional<Status> status;
    FrameReport report; // Of the frames since the status was last shown.
    std::array<std::optional<FrameReport::Render>, win32::Presenter::frames_in_flight> renders; // Each slot's last.
    std::optional<FrameReport::Render> last_completed; // Belongs to the presenter's completed().
    bool reports_timings = true;      // The renderer does. Otherwise its statistics are not collected in every frame.
    std::uint64_t renderer_frame = 0; // The last one whose timings were read.
    std::uint64_t renderer_instance = 0;          // The viewport's, as last taken in.
    kumihimo::ExternalTextureRequest request;     // The viewport's, as last presented.
    std::optional<inspection::Frame> shown_frame; // The last frame with the viewport.
    bool recording_failed = false;                // That was told.
    bool changed = true;
    const inspection::Observer observer{workbench, log, this};
    std::optional<ui::AgentPanel> agent_panel;
    std::optional<kumihimo::Signal<bool>> listening;       // As the menu shows it.
    std::string agents_name = "default";                   // Where agents connect.
    bool switch_listening = false;                         // A person asked for it.
    std::vector<std::pair<std::uint64_t, bool>> decisions; // By a person about waiting requests, not carried out yet.
    automation::Agent agent{workbench, observer};          // All that connect are one.
    std::optional<agent::Connection> connection;           // While agents can connect.

private:
    using Why = inspection::Unavailable::Why;

    RendererUse renderer_use(const pxr::VtDictionary& statistics) const {
        auto use = RendererUse::read(statistics);
        // OpenUSD 26.08 adds Storm's textures to its total twice: HdStResourceRegistry::_TallyResourceAllocation() does,
        // and then HdStRenderDelegate::GetRenderStats().
        if (renderer == hydra::storm() && use.memory && use.textures)
            *use.memory -= std::min(*use.memory, *use.textures);
        return use;
    }

    static inspection::Observed<inspection::Presentation::Transfers>
    observe_transfers(const pxr::VtDictionary& statistics) {
        const auto from = RendererTransfers::read(statistics);
        if (!from) return inspection::Unavailable{Why::unsupported, "The renderer does not report its transfers"};
        return inspection::Presentation::Transfers{from->mode,   from->fallback, from->copies, from->copied_bytes,
                                                   from->cpu[0], from->cpu[1],   from->cpu[2]};
    }

    inspection::Observed<inspection::Presentation::Memory> observe_memory(const pxr::VtDictionary& statistics) const {
        const auto use = renderer_use(statistics);
        if (!use.memory) return inspection::Unavailable{Why::unsupported, "The renderer does not report its memory"};
        return inspection::Presentation::Memory{*use.memory, use.primvars, use.topology, use.shaders, use.textures};
    }

    // Of the frame that the presenter last found completed, which it had to wait for anyway.
    inspection::Observed<inspection::Presentation::Timings> observe_timings() const {
        const auto& completed = presenter.completed();
        if (!completed) return inspection::Unavailable{Why::unmeasured, "No frame is known to be completed yet"};
        const auto measured = [](const std::optional<double>& time,
                                 const char* otherwise) -> inspection::Observed<double> {
            if (time) return *time;
            return inspection::Unavailable{Why::unmeasured, otherwise};
        };
        constexpr auto no_gpu_time = "The GPU time of this frame was not measured";
        constexpr auto no_scene = "This frame did not show the stage, or did with a former renderer";
        constexpr auto no_renderer_time = "The renderer reported no time for this frame";
        const bool rendered_scene = last_completed && last_completed->frame == completed->frame;
        const auto own = rendered_scene ? last_completed->renderer : std::nullopt;
        return inspection::Presentation::Timings{
            .frame = completed->frame,
            .cpu_render = measured(rendered_scene ? std::optional(last_completed->hydra) : std::nullopt, no_scene),
            .cpu_renderer = measured(own ? std::optional(own->cpu_wait) : std::nullopt, no_renderer_time),
            .cpu_fence_wait = completed->cpu_fence_wait,
            .cpu_swapchain_wait = completed->cpu_swapchain_wait,
            .cpu_idle_wait = completed->cpu_idle_wait,
            .gpu_span = measured(completed->gpu_producer, no_gpu_time),
            .gpu_renderer = measured(own ? own->gpu : std::nullopt, no_renderer_time),
            .gpu_copy = measured(completed->gpu_copy, no_gpu_time),
            .gpu_swapchain_wait = measured(completed->gpu_swapchain_wait, no_gpu_time),
            .gpu_ui = measured(completed->gpu_ui, no_gpu_time)};
    }

    // What the renderer reports about the frame it just rendered, but nothing if it reused an earlier one.
    std::optional<RendererTimings> new_renderer_timings() {
        if (!reports_timings) return std::nullopt;
        auto timings = RendererTimings::read(viewport.statistics());
        reports_timings = timings.has_value();
        if (timings && std::exchange(renderer_frame, timings->frame) == timings->frame) timings.reset();
        return timings;
    }

    kumihimo::ExternalTextureRequest viewport_request(float scale) const {
        auto requests = take(runtime->external_texture_requests(scale));
        if (requests.size() != 1) throw std::logic_error("The workbench shows exactly one viewport");
        return std::move(requests.front());
    }
};

// ---- Smoke test --------------------------------------------------------------------------------------------------

void expect(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error("Smoke test: " + message);
}

void expect_no_errors(Application& app, const char* when) {
    // HgiVulkan 26.08 compiles compute shaders to SPIR-V 1.6, which states their size as LocalSizeId, but does not
    // enable the maintenance4 feature that this requires.
    constexpr auto local_size = "VUID-RuntimeSpirv-LocalSizeId-06434";
    // Storm copies the buffer of a selection that grows and then writes to the copy. HgiVulkan waits in between, for a
    // timeline semaphore. The validation layer 1.3.290 reports a hazard nevertheless, and 1.4.350 does not.
    const auto grows = [](const std::string& error) {
        return error.find("SYNC-HAZARD-WRITE-AFTER-WRITE") != std::string::npos &&
               error.find("HdStVBOSimpleMemoryManager::_SimpleBufferArray::Reallocate") != std::string::npos;
    };
    // To show the depth, OpenUSD reads each image back into the same buffer. It waits for the copy, and that layer again
    // does not see it.
    const auto reads_depth = [](const std::string& error) {
        const std::string copy = "command: vkCmdCopyImageToBuffer";
        const auto first = error.find(copy);
        return error.find("SYNC-HAZARD-WRITE-AFTER-WRITE") != std::string::npos && first != std::string::npos &&
               error.find(copy, first + 1) != std::string::npos;
    };
    // Storm resolves its depth from several samples, which Vulkan counts as output of color. Before OpenUSD samples that
    // image, HgiVulkan 26.08 waits for the depth tests only. The layer 1.4.350 sees this, and 1.3.290 does not.
    const auto resolves_depth = [](const std::string& error) {
        return error.find("WRITE_AFTER_WRITE hazard detected. vkCmdPipelineBarrier") != std::string::npos &&
               error.find("/AOVs/depth[") != std::string::npos &&
               error.find("by the attachment storeOp") != std::string::npos &&
               error.find("VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT") != std::string::npos;
    };
    bool clean = true;
    for (const auto& error : app.hgi.take_errors())
        if (error.find(local_size) == std::string::npos && !grows(error) && !reads_depth(error) &&
            !resolves_depth(error)) {
            std::cerr << error << '\n';
            clean = false;
        }
    expect(clean, std::string("OpenUSD or Vulkan validation reported errors ") + when);
}

// Proves that validation errors reach take_errors(), so that their absence later means something.
void expect_validation(Application& app) {
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.minLod = 1; // Invalid: greater than maxLod.
    VkSampler sampler = VK_NULL_HANDLE;
    vkCreateSampler(app.device.device, &info, nullptr, &sampler);
    vkDestroySampler(app.device.device, sampler, nullptr);
    expect(!app.hgi.take_errors().empty(), "validation is off; set HGIVULKAN_DEBUG=1 and install the Khronos layer");
}

using Color = std::array<std::uint8_t, 3>;

Color encode_srgb(double red, double green, double blue) {
    const auto encode = [](double linear) {
        const auto value = linear <= 0.0031308 ? linear * 12.92 : 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
        return std::uint8_t(std::lround(std::clamp(value, 0.0, 1.0) * 255));
    };
    return {encode(red), encode(green), encode(blue)};
}

// Of a new workbench.
const auto background = workbench::color(workbench::DisplaySettings{}.background);

// A highlighted color of the fixture, whose shapes only emit light. Storm mixes the highlight with the color before it
// adds the emission; for other renderers, OpenUSD mixes it with the image, in 8 bits.
Color highlighted_color(const Application& app, double red, double green, double blue) {
    if (app.renderer == hydra::storm()) return encode_srgb(red + 0.5, green + 0.5, blue);
    return encode_srgb((red + 1) / 2, (green + 1) / 2, blue / 2);
}

// What tests/fixtures/flat_shapes.usda shows at a position in its camera's plane.
Color fixture_color(double x, double y, double time) {
    const auto left = -0.7 + time / 48;
    if (x >= left && x < left + 0.4 && y >= 0 && y < 0.4) return encode_srgb(1, 0.3, 0.02);
    if (y < -0.5) return encode_srgb(0.05, 0.4, 0.1);
    return encode_srgb(background[0], background[1], background[2]);
}

bool close(const Color& actual, const Color& expected, int tolerance = 1) {
    for (std::size_t channel = 0; channel < 3; ++channel)
        if (std::abs(int(actual[channel]) - int(expected[channel])) > tolerance) return false;
    return true;
}

// The captured pixel at a position in [0, 1) of the viewport.
Color viewport_pixel(const Application& app, const win32::Capture& capture, double u, double v) {
    const auto& content = app.request.content;
    const auto x = std::size_t((content.origin.x + u * content.size.width) * app.window.scale());
    const auto y = std::size_t((content.origin.y + v * content.size.height) * app.window.scale());
    const auto* bytes = &capture.pixels[(y * capture.extent.width + x) * 4];
    return {bytes[0], bytes[1], bytes[2]};
}

// For the checks that compare the view's pixels, which the heads-up display would cover in part.
const workbench::ShowHeadsUp without_heads_up{{.shown = false}};

// Compares the viewport's pixels in a capture with the fixture, and checks that the UI surrounds it. The camera has moved
// by `pan` in the fixture's plane.
void check_frame(Application& app, VkExtent2D size, std::array<double, 2> pan = {}) {
    win32::Capture capture;
    expect(app.frame(&capture), "a visible window presents");
    expect(capture.extent.width == size.width && capture.extent.height == size.height,
           "the swapchain follows the window's size");
    const auto aspect = double(app.request.extent.width) / app.request.extent.height;
    int checked = 0, object = 0;
    // Samples stay clear of the shapes' edges.
    for (const double v : {0.2, 0.35, 0.45, 0.65, 0.9})
        for (double u = 0.01; u < 0.995; u += 0.01) {
            const auto x = (2 * u - 1) * aspect + pan[0], y = 1 - 2 * v + pan[1];
            const auto expected = fixture_color(x, y, app.workbench.time());
            bool interior = true;
            for (const double dx : {-0.02, 0.02})
                for (const double dy : {-0.02, 0.02})
                    interior &= fixture_color(x + dx, y + dy, app.workbench.time()) == expected;
            if (!interior) continue;
            const auto actual = viewport_pixel(app, capture, u, v);
            if (!close(actual, expected)) {
                std::string message =
                    "the viewport differs from the fixture at " + std::to_string(u) + ", " + std::to_string(v) + ":";
                for (std::size_t i = 0; i < 3; ++i)
                    message += " " + std::to_string(actual[i]) + "/" + std::to_string(expected[i]);
                expect(false, message);
            }
            ++checked;
            object += y >= 0 && y < 0.4 && expected != fixture_color(x, 0.5, app.workbench.time());
        }
    expect(checked >= 150 && object >= 8, "too few comparable samples");
    const auto* corner = &capture.pixels[(std::size_t(3) * capture.extent.width - 2) * 4];
    expect(corner[0] > 0 && corner[0] == corner[1] && corner[1] == corner[2], "the UI's background surrounds the view");
}

RendererTransfers merlin_transfers(const Application& app) {
    const auto transfers = RendererTransfers::read(app.viewport.statistics());
    expect(transfers.has_value(), "Merlin reports its transfers");
    return *transfers;
}

// Merlin's images reached Hydra by copies on the GPU alone.
RendererTransfers check_merlin_transfers(const Application& app) {
    const auto transfers = merlin_transfers(app);
    expect(transfers.mode == "gpu-copy" && transfers.fallback == "none",
           "Merlin copies on the GPU, not by " + transfers.mode + " because of " + transfers.fallback);
    expect(transfers.cpu == std::array<std::uint64_t, 3>{}, "Merlin moves no image through the CPU");
    return transfers;
}

// Every frame copied each output once. OpenUSD asks renderers other than Storm for depth and IDs besides color, of which
// Merlin provides depth, prim ID and instance ID. Each has 4 bytes per pixel.
void check_merlin_copies(const Application& app, const RendererTransfers& before, std::uint64_t frames) {
    const auto after = check_merlin_transfers(app);
    const auto copies = after.copies - before.copies, bytes = after.copied_bytes - before.copied_bytes;
    const auto& extent = app.request.extent;
    std::cout << "Merlin: " << copies << " GPU copies, " << bytes << " bytes in " << frames << " frames of "
              << extent.width << " x " << extent.height << "; no CPU transfers\n";
    expect(copies == frames * 4 && bytes == copies * extent.width * extent.height * 4,
           "Merlin copies each output once in every frame");
}

// Reports 60 ordinary frames, and checks that their times were measured and are consistent. Merlin gives its own too.
void check_report(Application& app, bool merlin) {
    app.report.clear();
    const auto before = app.presenter.counters();
    const auto copies = app.viewport.copies();
    // The first frame that completes below was drawn before the last ones, which are still in flight.
    auto merlin_frame = app.renderer_frame - win32::Presenter::frames_in_flight;
    for (int i = 0; i < 60; ++i) {
        app.workbench.advance(1.0 / 60);
        app.window.poll(false);
        expect(app.frame(), "a measured frame presents");
        const auto& timings = app.presenter.completed();
        expect(timings && timings->gpu_producer && timings->gpu_copy && timings->gpu_swapchain_wait && timings->gpu_ui,
               "every completed frame has its GPU times");
        expect(*timings->gpu_copy > 0 && *timings->gpu_copy <= *timings->gpu_producer && *timings->gpu_ui > 0,
               "the copy is part of the producer's GPU time");
        const auto& render = app.last_completed;
        expect(render && render->renderer.has_value() == merlin, "Merlin, and only Merlin, reports its own times");
        if (merlin) {
            const auto& own = *render->renderer;
            expect(own.frame == ++merlin_frame, "Merlin's times belong to the frame that completed");
            expect(own.cpu_wait <= render->hydra, "Merlin waits inside the call that renders");
            expect(own.gpu && *own.gpu > 0 && *own.gpu + *timings->gpu_copy <= *timings->gpu_producer,
                   "Merlin's GPU time and the copy are parts of the producer's");
        }
        expect(timings->cpu_idle_wait == 0, "ordinary frames do not wait for the device to become idle");
    }
    const auto& extent = app.request.extent;
    const auto count = app.viewport.copies().count - copies.count;
    expect(count == 60 && app.viewport.copies().bytes - copies.bytes == count * extent.width * extent.height * 4,
           "KumiUSD copies color once in every frame");
    expect(app.presenter.counters().swapchains == before.swapchains, "ordinary frames keep the swapchain");
    expect(app.report.frames() == 60, "the report covers every frame");
    app.show_report();
    for (const auto& line : *app.status) std::cout << line.read() << '\n';
    expect(app.report.frames() == 0, "a report starts anew");
}

void resize(Application& app, VkExtent2D size) {
    RECT frame{0, 0, LONG(size.width), LONG(size.height)};
    AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(app.window.handle()));
    SetWindowPos(app.window.handle(), nullptr, 0, 0, frame.right - frame.left, frame.bottom - frame.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    app.window.poll(false);
}

// The center of a control, in physical pixels of the client area.
POINT center(const Application& app, std::string_view id) {
    const auto bounds = take(app.runtime->semantic(id)).visible_bounds(app.runtime->presentation().layout);
    return {LONG((bounds.origin.x + bounds.size.width / 2) * app.window.scale()),
            LONG((bounds.origin.y + bounds.size.height / 2) * app.window.scale())};
}

void click(Application& app, std::string_view id) {
    const auto [x, y] = center(app, id);
    SendMessageW(app.window.handle(), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    SendMessageW(app.window.handle(), WM_LBUTTONUP, 0, MAKELPARAM(x, y));
}

// Clicks at a position in the viewport, from 0 to 1.
void click_scene(Application& app, double u, double v, WPARAM held = 0) {
    const auto& content = app.request.content;
    const auto at = MAKELPARAM(LONG((content.origin.x + u * content.size.width) * app.window.scale()),
                               LONG((content.origin.y + v * content.size.height) * app.window.scale()));
    std::array<BYTE, 256> keys{};
    if (held & MK_SHIFT) keys[VK_SHIFT] = 0x80;
    if (held & MK_CONTROL) keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys.data());
    SendMessageW(app.window.handle(), WM_LBUTTONDOWN, MK_LBUTTON | held, at);
    SendMessageW(app.window.handle(), WM_LBUTTONUP, held, at);
    SetKeyboardState(std::array<BYTE, 256>{}.data());
    app.dispatch_input();
    app.settle();
}

// Chooses an item of a menu bar with the mouse.
void choose(Application& app, const std::string& menu, const std::string& item) {
    click(app, menu);
    app.dispatch_input();
    expect(app.frame(), "an open menu presents");
    click(app, menu + "-menu-item-" + item);
    app.dispatch_input();
    expect(app.open_menu->read().empty() && app.view_menu->open_menu().empty(), "a chosen item closes its menu");
}

// Presses a key while others are held.
void press(Application& app, WPARAM code, std::initializer_list<int> held) {
    std::array<BYTE, 256> keys{};
    for (const int key : held) keys[key] = 0x80;
    SetKeyboardState(keys.data());
    SendMessageW(app.window.handle(), code == VK_F10 ? WM_SYSKEYDOWN : WM_KEYDOWN, code, 1);
    SetKeyboardState(std::array<BYTE, 256>{}.data());
    app.dispatch_input();
}

// The heads-up display is in the corners of the view, says what was measured, and costs ordinary frames no readback.
void check_heads_up(Application& app, bool merlin) {
    const auto shows = [&](const char* id, const std::string& text) {
        const auto node = app.runtime->semantic(id);
        return node && node.value->name.find(text) != std::string::npos;
    };
    const auto playing = app.workbench.playing();
    const auto time = app.workbench.time();
    require(app.workbench, workbench::ShowHeadsUp{{.gpu = true, .subtree = true}});
    app.settle();
    expect(app.frame(), "the heads-up display presents");
    app.report.clear();
    const auto before = app.presenter.counters();
    const auto copies = app.viewport.copies().count;
    for (int i = 0; i < 60; ++i) {
        app.workbench.advance(1.0 / 60);
        app.window.poll(false); // Without settling, which would also update the timeline's texts.
        expect(app.frame(), "a frame below the heads-up display presents");
        expect(app.presenter.completed()->cpu_idle_wait == 0, "the heads-up display does not wait for the device");
    }
    const auto& after = app.presenter.counters();
    expect(after.frames == before.frames + 60 && after.capture_readbacks == before.capture_readbacks &&
               app.viewport.copies().count == copies + 60,
           "the heads-up display reads nothing back");
    expect(after.glyph_uploads <= before.glyph_uploads + win32::Presenter::frames_in_flight,
           "an unchanged heads-up display uploads no glyphs");
    app.show_report();
    win32::Capture capture;
    expect(app.frame(&capture), "measured figures present");
    for (const char* id : {"hud-renderer", "hud-view", "hud-figures", "hud-subtree"})
        std::cout << take(app.runtime->semantic(id)).name << '\n';
    const auto& extent = app.request.extent;
    expect(shows("hud-renderer", merlin ? "Merlin" : "Hydra: Storm") && shows("hud-renderer", "Hgi: Vulkan") &&
               shows("hud-renderer", std::to_string(extent.width) + " x " + std::to_string(extent.height)),
           "the renderer, its Hgi and the size are named");
    expect(shows("hud-view", "Camera: Camera\nComplexity: Low"), "the camera and complexity are named");
    expect(shows("hud-figures", "Playback: ") && shows("hud-figures", " FPS)") &&
               !shows("hud-figures", "Render (CPU): not") && !shows("hud-figures", "GPU scene span: not"),
           "the frames are measured");
    expect(shows("hud-figures", "GPU renderer: not measured") != merlin &&
               shows("hud-figures", "GPU memory: not reported") == merlin &&
               shows("hud-figures", "textures: ") != merlin,
           "what the renderer reports is shown, and what it does not is said");
    expect(shows("hud-subtree", "Mesh: ") && shows("hud-subtree", "Faces: "), "the whole stage is counted");

    // Each is in its corner of the view.
    const auto& view = app.request.content;
    const auto box = [&](const char* id) {
        return take(app.runtime->semantic(id)).visible_bounds(app.runtime->presentation().layout);
    };
    const auto near_edges = [&](const char* id, bool right, bool bottom) {
        const auto [origin, size] = box(id);
        const auto x = right ? view.origin.x + view.size.width - origin.x - size.width : origin.x - view.origin.x;
        const auto y = bottom ? view.origin.y + view.size.height - origin.y - size.height : origin.y - view.origin.y;
        return x >= 0 && x < 12 && y >= 0 && y < 12;
    };
    expect(near_edges("hud-subtree", false, false) && near_edges("hud-renderer", true, false) &&
               near_edges("hud-figures", false, true) && near_edges("hud-view", true, true),
           "the heads-up display is in the corners");
    const auto [origin, size] = box("hud-view");
    const auto u = (origin.x + 3 - view.origin.x) / view.size.width,
               v = (origin.y + 3 - view.origin.y) / view.size.height;
    expect(!close(viewport_pixel(app, capture, u, v),
                  fixture_color((2 * u - 1) * extent.width / extent.height, 1 - 2 * v, app.workbench.time())),
           "the heads-up display is drawn over the scene");

    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    expect(shows("hud-figures", "Playback: stopped"), "a still stage has no playback rate");
    press(app, 'D', {VK_CONTROL});
    app.settle();
    expect(app.frame() && !app.runtime->semantic("hud-renderer") && !app.runtime->semantic("hud-figures"),
           "Ctrl+D hides the heads-up display");
    press(app, 'D', {VK_CONTROL});
    app.settle();
    expect(app.frame() && shows("hud-figures", "Playback"), "Ctrl+D shows it again");
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SetTime{time});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    app.show_time(); // Also while the stage plays, when it waits otherwise. The Play button toggles what it shows.
}

// The keyboard opens a menu, moves in it and closes it.
void check_menus(Application& app) {
    press(app, VK_F10, {});
    press(app, VK_DOWN, {});
    expect(app.open_menu->read() == "file", "F10 and the down arrow open the first menu");
    expect(bool(app.runtime->presentation().tree.find("menus-file-menu-shortcut-open")), "a menu shows shortcuts");
    press(app, VK_DOWN, {});
    expect(app.runtime->focused() == "menus-file-menu-item-reopen", "the arrows move in a menu");
    press(app, VK_ESCAPE, {});
    expect(app.open_menu->read().empty(), "Escape closes a menu");
    press(app, VK_ESCAPE, {});
    click(app, "menus-file");
    app.dispatch_input();
    // A press outside a menu's own bar only closes it, also on the other bar.
    for (const char* open : {"", "camera"}) {
        click(app, "view-menus-camera");
        app.dispatch_input();
        expect(app.open_menu->read().empty() && app.view_menu->open_menu() == open, "one menu is open at a time");
    }
    const auto camera = app.workbench.scene_camera();
    click_scene(app, 0.9, 0.5); // Beside the menu.
    expect(app.view_menu->open_menu().empty() && app.workbench.scene_camera() == camera, "a press closes a menu");

    // The menu over the prim tree checks the kinds of prims that it shows.
    for (const bool shown : {true, false}) {
        click(app, "prim-menus-show");
        app.dispatch_input();
        const auto item = take(app.runtime->semantic("prim-menus-show-menu-item-undefined"));
        expect(item.role == kumihimo::SemanticRole::menu_item_checkbox && item.selected == !shown,
               "the Show menu says what is shown");
        press(app, VK_ESCAPE, {});
        app.dispatch_input();
        choose(app, "prim-menus-show", "undefined");
        app.settle();
        expect(app.workbench.prim_kinds().undefined == shown && app.open_prim_menu->read().empty() &&
                   app.kinds_shown[2]->read() == shown,
               "the Show menu shows and hides kinds of prims");
        expect(app.frame(), "the prim tree presents");
    }
}

// The scene debugger looks into the scene that the renderer draws, and follows it.
void check_hydra_scene(Application& app) {
    const auto shown = [&](const std::string& id) { return bool(app.runtime->semantic(id)); };
    const auto operate = [&](const std::string& id) {
        take(app.runtime->update([&](authoring::Change& change) {
            const std::string_view control = id;
            for (const std::string table : {"scene-prims", "scene-sources"})
                for (const std::string part : {"-item-", "-toggle-"})
                    if (control.starts_with(table + part))
                        change.reveal_item(table, std::string(control.substr((table + part).size())));
        }));
        click(app, id);
        app.dispatch_input();
        app.settle();
        expect(app.frame(), "the scene debugger presents");
    };
    const auto summary = [&] { return take(app.runtime->semantic("scene-summary")).name; };
    choose(app, "menus-window", "scene");
    app.settle();
    expect(app.frame() && app.scene->open().read() && !shown("properties"), "the Window menu opens the scene debugger");
    expect(!take(app.runtime->semantic("scene-index")).value.value_or("").empty(), "the renderer's scene has a name");
    operate("scene-prims-toggle-/World");
    operate("scene-prims-item-/World/Object");
    operate("scene-sources-toggle-xform");
    operate("scene-sources-item-xform/matrix");
    expect(summary().starts_with("matrix: "), "the scene debugger shows a value");
    // It follows the time, by itself.
    const auto playing = app.workbench.playing();
    const auto time = app.workbench.time();
    const auto matrix = [&](double code) {
        require(app.workbench, workbench::SetPlaying{false});
        require(app.workbench, workbench::SetTime{code});
        app.settle();
        app.frame();
        app.show_scene(); // As the loop does after a frame.
        expect(!app.scene->show(true), "the scene debugger rests in a still scene");
        std::string text;
        for (int row = 0; shown(authoring::table_cell_id("scene-value", std::to_string(row), "value")); ++row)
            text += take(app.runtime->semantic(authoring::table_cell_id("scene-value", std::to_string(row), "value")))
                        .value.value_or("");
        return text;
    };
    const auto first = matrix(0), second = matrix(48);
    std::cout << "Hydra's matrix: " << first << " and " << second << '\n';
    expect(!first.empty() && !second.empty() && first != second, "the scene debugger follows the time");
    require(app.workbench, workbench::SetTime{time});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    choose(app, "menus-window", "scene");
    app.settle();
    expect(app.frame() && !app.scene->open().read() && shown("properties"),
           "the Window menu closes the scene debugger");

    choose(app, "menus-window", "flags");
    app.settle();
    expect(app.frame() && app.debug_flags->is_open() && shown("debug-flags"), "the Window menu opens the debug flags");
    click(app, "debug-flags-close");
    app.dispatch_input();
    app.settle();
    expect(app.frame() && !app.debug_flags->is_open(), "the debug flags close");
}

// The button requests a command, and says what it does next.
void check_playing(Application& app) {
    expect(!app.runtime->focused(), "nothing has the focus at first");
    for (const bool playing : {false, true}) {
        press(app, VK_SPACE, {});
        expect(app.workbench.playing() == playing, "Space toggles playback without a focused control");
    }
    // The last two clicks arrive together, and cancel each other out.
    for (const auto& [clicks, playing] : {std::pair{1, false}, {1, true}, {2, true}}) {
        for (int i = 0; i < clicks; ++i) click(app, "play");
        app.dispatch_input();
        expect(app.workbench.playing() == playing &&
                   take(app.runtime->semantic("play")).name == (playing ? "Stop" : "Play"),
               "the button toggles playback");
    }
    for (const bool playing : {false, true}) {
        press(app, VK_SPACE, {}); // The button has the focus, and takes it once.
        expect(app.workbench.playing() == playing, "Space toggles playback");
    }
}

// The slider, the frame field and the arrow keys reach the time, and the scene on the screen follows it.
void check_timeline(Application& app) {
    const auto window = app.window.handle();
    const auto presents = [&](double time) {
        app.settle();
        expect(app.workbench.time() == time, "the timeline sets the time");
        expect(take(app.runtime->semantic("frame")).value == authoring::format_number(time), "the field shows it");
        check_frame(app, initial_size);
    };
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    click(app, "frames");
    app.dispatch_input();
    presents(24);
    const auto [x, y] = center(app, "frames");
    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(1279, y));
    SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(1279, y));
    app.dispatch_input();
    presents(48);
    click(app, "frame");
    app.dispatch_input();
    press(app, 'A', {VK_CONTROL});
    for (const wchar_t unit : std::wstring(L"36")) SendMessageW(window, WM_CHAR, unit, 1);
    press(app, VK_RETURN, {});
    presents(36);
    click(app, "play");
    click(app, "play"); // Which has the focus now, and leaves the arrows to the frames.
    app.dispatch_input();
    press(app, VK_LEFT, {});
    presents(35);
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
}

// The window passes on what the prim tree needs: presses, keys, text and the wheel.
void check_prims(Application& app) {
    const auto window = app.window.handle();
    const auto selects = [&](const char* path) {
        return app.workbench.selection() == pxr::SdfPathVector{pxr::SdfPath(path)};
    };
    const auto key = [&](WPARAM code) {
        SendMessageW(window, WM_KEYDOWN, code, 1);
        app.dispatch_input();
    };
    click(app, "prims-item-/World");
    app.dispatch_input();
    expect(selects("/World"), "a click selects a prim");
    key(VK_RIGHT);
    key(VK_DOWN);
    key(VK_RETURN);
    expect(selects("/World/Ground"), "keys expand, move and select in the prim tree");

    click(app, "prim-search");
    for (const wchar_t unit : std::wstring(L"Sur\xd83d\xde00")) SendMessageW(window, WM_CHAR, unit, 1);
    app.dispatch_input();
    expect(app.workbench.prim_rows()->search == "Sur\xf0\x9f\x98\x80", "typed text reaches the search");
    key(VK_BACK);
    expect(app.workbench.prim_rows()->matches == 2, "the search finds prims");
    expect(app.frame(), "a search presents");
    key(VK_ESCAPE);
    expect(app.workbench.prim_rows()->search.empty(), "Escape ends the search");

    // Every row, in a window too low for them.
    for (const char* path : {"/World/Materials/Green/Surface", "/World/Materials/Orange/Surface"})
        require(app.workbench, workbench::SelectPrims{{pxr::SdfPath(path)}});
    app.settle();
    resize(app, {800, 300});
    expect(app.frame(), "a low window presents");
    const auto offset = [&] { return app.runtime->scroll("prims")->geometry.offset.y; };
    auto at = center(app, "prims");
    ClientToScreen(window, &at);
    const auto wheel = [&](int notches) {
        const auto before = offset();
        SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, notches * WHEEL_DELTA), MAKELPARAM(at.x, at.y));
        app.dispatch_input();
        return offset() - before;
    };
    wheel(20);
    expect(offset() == 0 && wheel(-1) > 0 && wheel(1) < 0, "the wheel scrolls the prim tree");
    require(app.workbench, workbench::SelectPrims{});
    app.settle();
    resize(app, initial_size);
    expect(app.frame(), "the window presents again");
}

// The window shows the selected prim's properties, and its values follow the time.
void check_properties(Application& app) {
    const auto value = [&](const char* property) {
        return take(app.runtime->semantic(authoring::table_cell_id("properties", property, "value")))
            .value.value_or("");
    };
    const auto time = app.workbench.time();
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
    app.settle();
    expect(app.frame(), "properties present");
    const auto right = [&](const char* id) {
        const auto bounds = take(app.runtime->semantic(id)).visible_bounds(app.runtime->presentation().layout);
        return bounds.origin.x + bounds.size.width;
    };
    expect(app.request.content.origin.x - right("prims") < 40, "the tree fills the width beside the viewport");
    expect(value("doubleSided") == "false", "the window shows the selected prim's properties");
    const auto first_layer = [&] {
        return take(app.runtime->semantic(authoring::table_cell_id("layers", "0", "value"))).value.value_or("");
    };
    click(app, "inspector-tab-layers");
    app.dispatch_input();
    app.settle();
    expect(app.frame(), "the layers present");
    expect(first_layer().find("typeName: Mesh") != std::string::npos, "the window shows the selected prim's layers");
    click(app, "properties-item-accelerations");
    app.dispatch_input();
    app.settle();
    expect(app.frame() && app.workbench.property() == "accelerations", "a click selects a property");
    click(app, "inspector-tab-metadata");
    app.dispatch_input();
    app.settle();
    take(app.runtime->update([](authoring::Change& change) { change.reveal_item("properties", "xformOp:translate"); }));
    for (const auto& [code, text] : {std::pair{0.0, "(-0.5, 0, 0)"}, {48.0, "(0.5, 0, 0)"}}) {
        require(app.workbench, workbench::SetTime{code});
        app.settle();
        expect(value("xformOp:translate") == text, "a value follows the time");
    }
    require(app.workbench, workbench::SetTime{time});
    require(app.workbench, workbench::SetPlaying{true});
    require(app.workbench, workbench::SelectPrims{});
    app.settle();
}

// The window passes on the other buttons, Alt and the wheel, and the camera's view reaches the screen.
void check_camera(Application& app) {
    const auto window = app.window.handle();
    const auto from = center(app, "viewport");
    const auto send = [&](UINT message, WPARAM held, LONG right, LONG down) {
        SendMessageW(window, message, held, MAKELPARAM(from.x + right, from.y + down));
    };
    const auto alt = [](bool down) {
        std::array<BYTE, 256> keys{};
        GetKeyboardState(keys.data());
        keys[VK_MENU] = down ? 0x80 : 0;
        SetKeyboardState(keys.data());
    };
    const pxr::SdfPath prim("/Camera");
    expect(app.workbench.scene_camera() == prim, "the stage opens with the camera of the command line");
    alt(true);
    send(WM_MBUTTONDOWN, MK_MBUTTON, 0, 0);
    expect(GetCapture() == window, "a drag captures the mouse");
    send(WM_MOUSEMOVE, MK_MBUTTON, 40, 10);
    send(WM_MBUTTONUP, 0, 60, -20);
    alt(false);
    expect(GetCapture() != window, "the end of a drag releases the mouse");
    app.dispatch_input();
    expect(app.workbench.scene_camera().IsEmpty(), "a drag takes over from the scene's camera");
    // The fixture's camera shows two units from bottom to top, and the scene follows the pointer.
    const auto unit = 2 / double(app.request.extent.height);
    check_frame(app, initial_size, {-60 * unit, -20 * unit});

    const auto height = app.workbench.view_height(1);
    require(app.workbench, workbench::ShowHeadsUp{});
    app.settle();
    auto at = center(app, "hud-renderer"); // Which leaves its input to the scene.
    ClientToScreen(window, &at);
    SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(at.x, at.y));
    app.dispatch_input();
    require(app.workbench, without_heads_up);
    app.settle();
    expect(app.workbench.view_height(1) < height, "the wheel zooms in");
    alt(true);
    send(WM_RBUTTONDOWN, MK_RBUTTON, 0, 0);
    send(WM_MOUSEMOVE, MK_RBUTTON, -200, 0);
    ReleaseCapture(); // As when another window takes the mouse.
    send(WM_MOUSEMOVE, 0, 300, 0);
    alt(false);
    app.dispatch_input();
    expect(app.workbench.view_height(1) > height, "a drag zooms out, until the mouse is lost");
    choose(app, "view-menus-camera", "reset");
    expect(app.workbench.scene_camera() == prim, "a menu resets the view");
    check_frame(app, initial_size);
    choose(app, "view-menus-camera", "frame");
    expect(app.workbench.scene_camera().IsEmpty() && app.workbench.view_height(1) > 6, "a menu frames the stage");
    require(app.workbench, workbench::ResetCamera{});
}

// A click selects what the scene shows there, which is then highlighted unless time passes. The information about a prim
// follows the pointer.
void check_picking(Application& app) {
    const pxr::SdfPath object("/World/Object"), ground("/World/Ground");
    const auto selects = [&](const pxr::SdfPathVector& paths) { return app.workbench.selection() == paths; };
    const auto aspect = double(app.request.extent.width) / app.request.extent.height;
    // At the first time code, the object is around x = -0.5 and y = 0.2 in the camera's plane.
    const auto u = (1 - 0.5 / aspect) / 2;
    const auto pixel = [&](double at_u, double at_v) {
        win32::Capture capture;
        expect(app.frame(&capture), "a highlight presents");
        return viewport_pixel(app, capture, at_u, at_v);
    };
    const auto highlighted = [&](const Color& color, double red, double green, double blue) {
        return close(color, highlighted_color(app, red, green, blue), 3);
    };
    const auto time = app.workbench.time();
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::SetTime{0});
    app.settle();
    expect(app.frame(), "a still scene presents");
    click_scene(app, u, 0.4);
    expect(selects({object}), "a click selects what it hits");
    expect(highlighted(pixel(u, 0.4), 1, 0.3, 0.02) && close(pixel(0.5, 0.9), fixture_color(0, -0.8, 0)),
           "the selected prim is highlighted, and no other");
    click_scene(app, 0.5, 0.9, MK_SHIFT);
    expect(selects({object, ground}), "Shift adds what is in front, not what lies behind it");
    expect(highlighted(pixel(0.5, 0.9), 0.05, 0.4, 0.1), "all selected prims are highlighted");
    click_scene(app, u, 0.4, MK_CONTROL);
    expect(selects({ground}) && close(pixel(u, 0.4), fixture_color(-0.5, 0.2, 0)), "Control toggles");
    require(app.workbench, workbench::SetPlaying{true});
    expect(close(pixel(0.5, 0.9), fixture_color(0, -0.8, 0)), "nothing is highlighted while time passes");
    require(app.workbench, workbench::SetPlaying{false});
    expect(highlighted(pixel(0.5, 0.9), 0.05, 0.4, 0.1), "the highlight returns");

    // The highlight survives the prim's replacement.
    const auto stage = app.workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    stage->GetPrimAtPath(ground).SetInstanceable(true);
    app.settle();
    expect(highlighted(pixel(0.5, 0.9), 0.05, 0.4, 0.1), "a changed prim stays highlighted");
    stage->GetPrimAtPath(ground).ClearInstanceable();
    app.settle();
    click_scene(app, 0.5, 0.2, MK_SHIFT);
    expect(selects({ground}), "Shift keeps the selection on the background");
    click_scene(app, 0.5, 0.2);
    expect(selects({}), "a click on the background clears the selection");
    check_frame(app, initial_size);

    const auto move = [&](double at_u, double at_v) {
        const auto& content = app.request.content;
        SendMessageW(app.window.handle(), WM_MOUSEMOVE, 0,
                     MAKELPARAM(LONG((content.origin.x + at_u * content.size.width) * app.window.scale()),
                                LONG((content.origin.y + at_v * content.size.height) * app.window.scale())));
        app.dispatch_input();
        app.show_prim_info();
        return app.prim_info->read();
    };
    expect(move(u, 0.4).empty(), "nothing is told at first");
    press(app, 'I', {VK_SHIFT});
    expect(app.workbench.prim_info(), "Shift+I shows the information");
    expect(move(u, 0.4).starts_with("/World/Object (Mesh)") &&
               app.prim_info->read().find("/World/Materials/Orange") != std::string::npos,
           "the prim under the pointer is described");
    expect(app.frame() && app.runtime->semantic("prim-info"), "the information is in the view");
    expect(move(0.5, 0.2).empty(), "the background is not described");
    choose(app, "view-menus-display", "info");
    app.settle();
    expect(move(u, 0.4).empty() && !app.workbench.prim_info(), "the menu hides the information");
    require(app.workbench, workbench::SetTime{time});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    expect(app.frame(), "the scene presents after picking");
}

// Clicks on instances select by the mode of the Select menu.
void check_picking_instances(Application& app, const Options& options) {
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-picking-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto root = directory / "root.usda";
    // From left to right: two point instances, and two native instances of a model that has a mesh.
    std::ofstream(root, std::ios::binary) << R"(#usda 1.0
def Camera "Camera"
{
    token projection = "orthographic"
    float horizontalAperture = 40
    float verticalAperture = 10
    float2 clippingRange = (1, 20)
    double3 xformOp:translate = (0, 0, 10)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
class "Model" (kind = "component")
{
    def Mesh "Shape"
    {
        int[] faceVertexCounts = [4]
        int[] faceVertexIndices = [0, 1, 2, 3]
        point3f[] points = [(-0.4, -0.4, 0), (0.4, -0.4, 0), (0.4, 0.4, 0), (-0.4, 0.4, 0)]
        uniform token subdivisionScheme = "none"
    }
}
def PointInstancer "Points"
{
    rel prototypes = </Points/Prototype>
    int[] protoIndices = [0, 0]
    point3f[] positions = [(-1.5, 0, 0), (-0.5, 0, 0)]
    def "Prototype" (references = </Model>) {}
}
def Xform "Third" (
    instanceable = true
    references = </Model>
)
{
    double3 xformOp:translate = (0.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Xform "Fourth" (
    instanceable = true
    references = </Model>
)
{
    double3 xformOp:translate = (1.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
)";
    const auto name = root.u8string();
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    app.settle();
    expect(app.frame(), "a stage with instances presents");
    // The camera shows four units from left to right, and more from bottom to top.
    using Selection = std::pair<std::string, std::optional<int>>;
    const auto picks = [&](double x) {
        click_scene(app, (x + 2) / 4, 0.5);
        const auto& selection = app.workbench.selection();
        expect(selection.size() == 1, "a click selects one prim of the instances");
        const auto& instances = app.workbench.selected_instances();
        const auto found = instances.find(selection.front());
        return Selection{selection.front().GetString(),
                         found == instances.end() ? std::nullopt : std::optional(*found->second.begin())};
    };
    const auto check = [&](const char* mode, const std::array<Selection, 4>& expected) {
        choose(app, "view-menus-select", mode);
        app.settle();
        expect(app.frame(), "the scene presents after a choice of what to select");
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const auto actual = picks(double(i) - 1.5);
            expect(actual == expected[i], std::string("in the mode ") + mode + ", instance " + std::to_string(i) +
                                              " selects " + actual.first +
                                              (actual.second ? " " + std::to_string(*actual.second) : ""));
        }
    };
    check("instances", {Selection{"/Points", 0}, {"/Points", 1}, {"/Third", {}}, {"/Fourth", {}}});
    check("models", {Selection{"/Points/Prototype", {}}, {"/Points/Prototype", {}}, {"/Third", {}}, {"/Fourth", {}}});
    check("prototypes", {Selection{"/Points/Prototype/Shape", 0},
                         {"/Points/Prototype/Shape", 1},
                         {"/Third/Shape", {}},
                         {"/Fourth/Shape", {}}});
    check("prims", {Selection{"/Points", {}}, {"/Points", {}}, {"/Third", {}}, {"/Fourth", {}}});
    expect(app.frame(), "a highlighted instance presents");

    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
}

// What the menu over the view sets reaches the screen, and the image can be saved and copied.
void check_display(Application& app, const Options& options) {
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-display-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto root = directory / "root.usda";
    // From left to right: a square of each purpose, and a turned one that subdivision rounds. A red light shines on them.
    std::ofstream(root, std::ios::binary) << R"(#usda 1.0
def Camera "Camera"
{
    token projection = "orthographic"
    float horizontalAperture = 40
    float verticalAperture = 10
    float2 clippingRange = (1, 20)
    double3 xformOp:translate = (0, 0, 10)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Camera "Near"
{
    token projection = "orthographic"
    float horizontalAperture = 4
    float verticalAperture = 4
    float2 clippingRange = (1, 20)
    double3 xformOp:translate = (1.5, 0, 10)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
class "Square"
{
    int[] faceVertexCounts = [4]
    int[] faceVertexIndices = [0, 1, 2, 3]
    point3f[] points = [(-0.4, -0.4, 0), (0.4, -0.4, 0), (0.4, 0.4, 0), (-0.4, 0.4, 0)]
    float3[] extent = [(-0.4, -0.4, 0), (0.4, 0.4, 0)]
    color3f[] primvars:displayColor = [(0.5, 0.5, 0.5)]
    uniform token subdivisionScheme = "none"
}
def Mesh "Guide" (inherits = </Square>)
{
    uniform token purpose = "guide"
    double3 xformOp:translate = (-1.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Mesh "Proxy" (inherits = </Square>)
{
    uniform token purpose = "proxy"
    double3 xformOp:translate = (-0.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Mesh "Render" (inherits = </Square>)
{
    uniform token purpose = "render"
    double3 xformOp:translate = (0.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Mesh "Round" (inherits = </Square>)
{
    uniform token subdivisionScheme = "catmullClark"
    uniform token interpolateBoundary = "edgeOnly"
    double3 xformOp:translate = (1.5, 0, 0)
    double xformOp:rotateZ = 20
    uniform token[] xformOpOrder = ["xformOp:translate", "xformOp:rotateZ"]
}
def DistantLight "Light"
{
    color3f inputs:color = (1, 0, 0)
    float inputs:intensity = 15000
}
)";
    const auto name = root.u8string();
    const auto playing = app.workbench.playing();
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    const auto image = [&] {
        app.settle();
        app.frame();
        for (int i = 0; i < 30 && app.changed; ++i) app.frame();
        expect(!app.changed, "a still view converges before its image is read");
        auto read = app.viewport.read();
        expect(bool(read), "the view has an image");
        return std::move(*read);
    };
    // Where the camera shows a position: four units from left to right.
    const auto at = [](const win32::Capture& capture, double x, double y) {
        const auto [width, height] = capture.extent;
        const auto column = std::size_t((x + 2) / 4 * width), row = std::size_t(height / 2. - y / 4 * width);
        const auto* bytes = &capture.pixels[(row * width + column) * 4];
        return Color{bytes[0], bytes[1], bytes[2]};
    };
    const auto of = [&](workbench::Background value) {
        const auto color = workbench::color(value);
        return encode_srgb(color[0], color[1], color[2]);
    };
    const auto choose_in = [&](const std::string& menu, const std::string& submenu, const std::string& item) {
        click(app, "view-menus-" + menu);
        app.dispatch_input();
        click(app, "view-menus-" + menu + "-menu-item-" + submenu);
        app.dispatch_input();
        expect(app.frame(), "an open submenu presents");
        click(app, "view-menus-" + menu + "-menu-item-" + submenu + "-menu-item-" + item);
        app.dispatch_input();
        expect(app.view_menu->open_menu().empty(), "a chosen item of a submenu closes the menu");
    };
    using workbench::Background;
    const auto dark = of(Background::dark_grey);
    constexpr double guide = -1.5, proxy = -0.5, render = 0.5, round = 1.5;

    const auto first = image();
    expect(close(at(first, guide, 0), dark) && close(at(first, render, 0), dark) &&
               !close(at(first, proxy, 0), dark, 20) && !close(at(first, round, 0), dark, 20),
           "guides and render prims are hidden at first");
    choose_in("display", "purposes", "guide");
    choose_in("display", "purposes", "render");
    choose_in("display", "purposes", "proxy");
    auto now = image();
    expect(!close(at(now, guide, 0), dark, 20) && !close(at(now, render, 0), dark, 20) &&
               close(at(now, proxy, 0), dark),
           "the menu chooses the purposes");
    require(app.workbench, workbench::ShowPurposes{});

    // The lights: red from the stage, white at the camera, and around everything.
    const auto lit = [&](workbench::Lights lights) {
        require(app.workbench, workbench::SetLights{lights});
        return image();
    };
    const auto red = [&](const Color& color) { return color[0] > color[1] + 30 && color[0] > color[2] + 30; };
    const auto grey = [](const Color& color) {
        return std::abs(color[0] - color[1]) < 3 && std::abs(color[1] - color[2]) < 3;
    };
    expect(red(at(lit({true, false}), proxy, 0)), "the stage's light is on");
    auto color = at(lit({false, true}), proxy, 0);
    expect(grey(color) && color[0] > 90, "the camera's light is on alone");
    expect(at(lit({false, false}), proxy, 0)[0] < 12, "without a light, it is dark");
    now = lit({false, false, true, true});
    expect(at(now, proxy, 0)[0] > 60 && !close(at(now, guide, 0), dark, 10), "a dome light shows its texture");
    now = lit({false, false, true, false});
    expect(at(now, proxy, 0)[0] > 60 && close(at(now, guide, 0), dark), "a dome light hides its texture");
    require(app.workbench, workbench::SetLights{});

    // The shading modes, by their keys.
    const auto differ = [](const win32::Capture& a, const win32::Capture& b) {
        std::size_t count = 0;
        for (std::size_t i = 0; i < a.pixels.size(); ++i) count += std::abs(int(a.pixels[i]) - int(b.pixels[i])) > 2;
        return count;
    };
    require(app.workbench, workbench::ShowPurposes{{.proxy = false}});
    require(app.workbench, workbench::SelectPrims{});
    const auto smooth = image();
    std::vector<win32::Capture> lines;
    for (const char key : {'0', '4'}) {
        press(app, key, {VK_CONTROL});
        expect(app.workbench.display().shading ==
                   (key == '0' ? workbench::Shading::wireframe : workbench::Shading::points),
               "the keys for lines and points arrive");
        lines.push_back(image());
        expect(close(at(lines.back(), round, 0), dark), "lines and points leave the faces out");
        bool drawn = false;
        for (std::size_t i = 0; i < lines.back().pixels.size(); i += 4)
            drawn |= !close({lines.back().pixels[i], lines.back().pixels[i + 1], lines.back().pixels[i + 2]}, dark, 4);
        expect(drawn, "lines and points are drawn");
    }
    expect(differ(lines[0], lines[1]) > 0, "lines are not points");
    press(app, '1', {VK_CONTROL});
    now = image();
    expect(close(at(now, round, 0), at(smooth, round, 0)) && differ(now, smooth) > 0, "lines are drawn on the faces");
    press(app, '6', {VK_CONTROL});
    now = image();
    expect(close(at(now, round, 0), encode_srgb(0.5, 0.5, 0.5), 2), "the geometry alone has its color, without light");
    choose_in("display", "shading", "smooth");
    expect(differ(image(), smooth) == 0, "the menu returns to smooth shading");

    // Finer division rounds the corner off.
    const double x = round + 0.215, y = 0.461;
    expect(!close(at(smooth, x, y), dark, 20), "a low complexity leaves the corner");
    choose_in("display", "complexity", "very_high");
    now = image();
    expect(close(at(now, x, y), dark) && !close(at(now, round, 0), dark, 20), "a high complexity rounds the corner");
    press(app, VK_OEM_MINUS, {VK_CONTROL});
    expect(app.workbench.display().complexity == workbench::Complexity::high, "Ctrl+- lowers the complexity");
    press(app, VK_ADD, {VK_CONTROL}); // Names the same key in every layout.
    expect(app.workbench.display().complexity == workbench::Complexity::very_high, "Ctrl++ raises the complexity");
    choose_in("display", "complexity", "low");

    for (const auto& [key, value] : {std::pair{"black", Background::black},
                                     {"white", Background::white},
                                     {"light_grey", Background::light_grey}}) {
        choose_in("display", "background", key);
        expect(close(at(image(), guide, 0), of(value)), std::string("the background is ") + key);
    }
    choose_in("display", "background", "dark_grey");

    // OpenUSD 26.08 draws the boxes only with Storm: HdxBoundingBoxTask needs the state of Storm's render pass.
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/Round")}});
    const auto boxed = image();
    press(app, 'B', {VK_CONTROL});
    const auto plain = image();
    expect((differ(boxed, plain) > 0) == (app.renderer == hydra::storm()), "Ctrl+B hides the bounding boxes");
    press(app, 'B', {VK_CONTROL});
    require(app.workbench, workbench::SelectPrims{});

    const auto wide = image();
    choose_in("camera", "cameras", "/Near");
    now = image();
    expect(app.workbench.scene_camera() == pxr::SdfPath("/Near") && !close(at(now, 0, 0.2), dark, 20),
           "the menu chooses a camera");
    choose_in("camera", "cameras", "free");
    expect(app.workbench.scene_camera().IsEmpty() && close(at(image(), 0, 0.2), at(now, 0, 0.2)),
           "the free camera keeps the view");
    choose_in("camera", "cameras", "/Camera");
    expect(differ(image(), wide) == 0, "the first camera shows the same again");

    // The image is what the view shows, without the UI, and goes where the person says.
    std::filesystem::path suggested, target = directory / L"\u753b\u50cf.png";
    const auto choose_image = std::exchange(app.choose_image, [&](const std::filesystem::path& suggestion) {
        suggested = suggestion;
        return std::optional(target);
    });
    choose(app, "view-menus-camera", "save");
    expect(suggested == (directory / "root_Camera_0000.png").make_preferred(), "a name is suggested for the image");
    const auto target_name = target.u8string();
    const auto file = pxr::HioImage::OpenForReading(std::string(target_name.begin(), target_name.end()));
    expect(file && file->GetWidth() == int(wide.extent.width) && file->GetHeight() == int(wide.extent.height) &&
               file->GetFormat() == pxr::HioFormatUNorm8Vec3srgb,
           "an image is saved");
    win32::Capture saved{wide.extent, std::vector<std::uint8_t>(wide.pixels.size(), 255)};
    std::vector<std::uint8_t> packed(wide.pixels.size() / 4 * 3);
    pxr::HioImage::StorageSpec storage;
    storage.width = file->GetWidth();
    storage.height = file->GetHeight();
    storage.depth = 1;
    storage.format = file->GetFormat();
    storage.data = packed.data();
    expect(file->Read(storage), "the saved image can be read");
    for (std::size_t i = 0; i < packed.size(); ++i) saved.pixels[i / 3 * 4 + i % 3] = packed[i];
    expect(saved.pixels == wide.pixels, "the saved image is the one in the view");
    win32::Capture window;
    expect(app.frame(&window), "the view presents after its image was read");
    expect(close(viewport_pixel(app, window, (round + 2) / 4, 0.5), at(wide, round, 0)),
           "the image has the view's colors");

    // Every pixel shows its own pixel of the image, wherever the panes end. Lines would show a lost row.
    press(app, '1', {VK_CONTROL});
    const auto height = app.top_height->read();
    for (const float part : {0.f, 0.25f, 0.5f, 0.75f}) {
        take(app.runtime->update([&](authoring::Change& change) { change.set(*app.top_height, height + part); }));
        expect(app.frame(), "the panes move");
        const auto drawn = image();
        expect(app.frame(&window), "the moved panes present");
        const auto& content = app.request.content;
        const auto scale = app.window.scale();
        const auto left = std::lround(content.origin.x * scale), top = std::lround(content.origin.y * scale);
        const auto right = std::lround((content.origin.x + content.size.width) * scale),
                   bottom = std::lround((content.origin.y + content.size.height) * scale);
        std::size_t wrong = 0;
        for (auto row = top; row < bottom; ++row)
            for (auto column = left; column < right; ++column) {
                const auto* shown = &window.pixels[(std::size_t(row) * window.extent.width + column) * 4];
                const auto* own = &drawn.pixels[(std::size_t(row - top) * drawn.extent.width + (column - left)) * 4];
                wrong += !close({shown[0], shown[1], shown[2]}, {own[0], own[1], own[2]});
            }
        expect(wrong == 0, std::to_string(wrong) + " pixels show another one of the image, with a height of " +
                               std::to_string(content.size.height));
    }
    take(app.runtime->update([&](authoring::Change& change) { change.set(*app.top_height, height); }));
    press(app, '2', {VK_CONTROL});
    expect(app.frame(), "the panes move back");

    target = directory / "missing" / "image.png";
    choose(app, "view-menus-camera", "save");
    expect(!app.message->read().empty(), "an image that cannot be saved is told");
    app.choose_image = choose_image;
    std::optional<win32::Capture> copied;
    const auto copy_image = std::exchange(app.copy_image, [&](const win32::Capture& capture) { copied = capture; });
    choose(app, "view-menus-camera", "copy");
    expect(copied && copied->pixels == wide.pixels && app.message->read().empty(), "the image is copied");
    app.copy_image = copy_image;

    require(app.workbench, workbench::ShowPurposes{});
    expect(app.workbench.display() == workbench::DisplaySettings{.heads_up = without_heads_up.heads_up},
           "the settings are as at first");
    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
}

// Chooses an item in a submenu of a menu bar with the mouse.
void choose(Application& app, const std::string& menu, const std::string& submenu, const std::string& item) {
    click(app, menu);
    app.dispatch_input();
    click(app, menu + "-menu-item-" + submenu);
    app.dispatch_input();
    expect(app.frame(), "an open submenu presents");
    click(app, menu + "-menu-item-" + submenu + "-menu-item-" + item);
    app.dispatch_input();
    expect(app.view_menu->open_menu().empty(), "a chosen item of a submenu closes the menu");
}

// The image in the view, once the renderer has converged.
win32::Capture still_image(Application& app) {
    app.settle();
    app.frame();
    for (int i = 0; i < 30 && app.changed; ++i) app.frame();
    expect(!app.changed, "a still view converges before its image is read");
    auto image = app.viewport.read();
    expect(bool(image), "the view has an image");
    return std::move(*image);
}

// The renderer's setting with this name for people, and its field in the dialog.
std::pair<workbench::SettingValue, std::string> renderer_setting(const Application& app, const std::string& name) {
    const auto settings = app.workbench.renderer()->settings();
    const auto found = std::ranges::find(settings, name, &workbench::RendererSetting::name);
    expect(found != settings.end(), "the renderer has the setting " + name);
    return {found->value, "renderer-setting-" + std::to_string(found - settings.begin())};
}

// Replaces the text of a field in the renderer's dialog.
void type_setting(Application& app, const std::string& name, const std::wstring& text) {
    click(app, renderer_setting(app, name).second);
    app.dispatch_input();
    press(app, 'A', {VK_CONTROL});
    for (const wchar_t unit : text) SendMessageW(app.window.handle(), WM_CHAR, unit, 1);
    app.dispatch_input();
}

// The renderer's outputs reach the screen as OpenUSD colors them, and its settings change the image.
void check_renderer(Application& app, const Options& options) {
    const bool storm = app.renderer == hydra::storm();
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-renderer-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto root = directory / "root.usda";
    // Two squares, the right one halfway to the camera, which sees depths from 0 to 20.
    std::ofstream(root, std::ios::binary) << R"(#usda 1.0
def Camera "Camera"
{
    token projection = "orthographic"
    float horizontalAperture = 20
    float verticalAperture = 20
    float2 clippingRange = (0, 20)
    double3 xformOp:translate = (0, 0, 10)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
class "Square"
{
    int[] faceVertexCounts = [4]
    int[] faceVertexIndices = [0, 1, 2, 3]
    point3f[] points = [(-0.3, -0.3, 0), (0.3, -0.3, 0), (0.3, 0.3, 0), (-0.3, 0.3, 0)]
    float3[] extent = [(-0.3, -0.3, 0), (0.3, 0.3, 0)]
    color3f[] primvars:displayColor = [(0.1, 0.1, 0.1)]
    uniform token subdivisionScheme = "none"
}
def Mesh "Far" (inherits = </Square>)
{
    double3 xformOp:translate = (-0.5, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
def Mesh "Near" (inherits = </Square>)
{
    double3 xformOp:translate = (0.5, 0, 5)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
)";
    const auto name = root.u8string();
    const auto playing = app.workbench.playing();
    const pxr::SdfPath far_square("/Far"), near_square("/Near");
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    app.settle();
    // Where the camera shows a position: two units from top to bottom.
    const auto at = [](const win32::Capture& capture, double x, double y) {
        const auto [width, height] = capture.extent;
        const auto column = std::size_t(width / 2. + x * height / 2), row = std::size_t(height / 2. - y * height / 2);
        const auto* bytes = &capture.pixels[(row * width + column) * 4];
        return Color{bytes[0], bytes[1], bytes[2]};
    };
    const std::string menu = "view-menus-renderer";
    const auto color = still_image(app);

    // The depth from the nearest to the farthest point as a grey, not encoded: 5/20, 10/20 and 1.
    choose(app, menu, "outputs", "depth");
    auto image = still_image(app);
    const auto grey = [](int value) { return Color{std::uint8_t(value), std::uint8_t(value), std::uint8_t(value)}; };
    std::cout << "Depth: " << int(at(image, 0.5, 0)[0]) << ' ' << int(at(image, -0.5, 0)[0]) << ' '
              << int(at(image, 0, 0.8)[0]) << '\n';
    expect(close(at(image, 0.5, 0), grey(0)) && close(at(image, -0.5, 0), grey(85)) &&
               close(at(image, 0, 0.8), grey(255)),
           "the depth is shown");
    require(app.workbench, workbench::ShowHeadsUp{});
    app.settle();
    expect(app.frame() && take(app.runtime->semantic("hud-renderer")).name.ends_with("\nAOV: depth"),
           "the heads-up display names the output");
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SelectPrims{{far_square}});
    app.settle();
    expect(app.frame(), "a selection presents without color");
    // Renderers other than Storm have nothing to pick from, and a click then keeps the selection.
    expect(app.viewport.can_pick() == storm, "only Storm picks without color");
    click_scene(app, 0.5 + 0.25 * app.request.extent.height / app.request.extent.width, 0.5);
    expect(app.workbench.selection() == pxr::SdfPathVector{storm ? near_square : far_square},
           "a click selects only what is known to be there");
    require(app.workbench, workbench::SelectPrims{});

    // IDs have the colors that OpenUSD gives them.
    choose(app, menu, "outputs", "primId");
    image = still_image(app);
    const auto id_color = [](int id) {
        const auto bits = std::int32_t(std::uint32_t(id) * 11629091u);
        const auto mixed = std::int32_t(std::uint32_t(bits) << 8) >> 8 ^ bits >> 24;
        return Color{std::uint8_t(mixed), std::uint8_t(mixed >> 8), std::uint8_t(mixed >> 16)};
    };
    const auto id_at = [&](double x, double y) {
        for (int id = -1; id < 1000; ++id)
            if (at(image, x, y) == id_color(id)) return id;
        return -2;
    };
    std::cout << "IDs: " << id_at(0, 0.8) << ' ' << id_at(-0.5, 0) << ' ' << id_at(0.5, 0) << '\n';
    expect(id_at(0, 0.8) == -1 && id_at(-0.5, 0) >= 0 && id_at(0.5, 0) >= 0 && id_at(-0.5, 0) != id_at(0.5, 0),
           "the IDs are shown");
    // Merlin's normals have their axes as colors, from -1 to 1. Both squares face along Z, and the background has none.
    if (!storm) {
        choose(app, menu, "outputs", "normal");
        app.settle();
        expect(app.frame(), "the normals present");
        const auto transfers = merlin_transfers(app);
        for (int i = 0; i < 10; ++i) expect(app.frame(), "the normals present again");
        const auto after = merlin_transfers(app);
        expect(after.mode == "gpu-copy" && after.copies > transfers.copies && after.cpu == transfers.cpu,
               "Merlin's normals do not pass through the CPU");
        image = still_image(app);
        const Color facing{128, 128, 255};
        expect(close(at(image, -0.5, 0), facing) && close(at(image, 0.5, 0), facing) &&
                   close(at(image, 0, 0.8), grey(128)),
               "the normals are shown");
    }
    // The others at least present. A resize replaces their images too.
    for (const auto& output : app.workbench.renderer()->outputs()) {
        require(app.workbench, workbench::ShowOutput{output});
        still_image(app);
        std::cout << "Output: " << output << '\n';
    }
    require(app.workbench, workbench::ShowOutput{pxr::TfToken("depth")});
    for (const VkExtent2D size : {VkExtent2D{800, 600}, initial_size}) {
        resize(app, size);
        expect(close(at(still_image(app), -0.5, 0), grey(85)), "the depth follows the window's size");
    }
    choose(app, menu, "outputs", "color");
    expect(still_image(app).pixels == color.pixels, "color returns");
    expect_no_errors(app, "with other outputs");

    // Neither Storm nor Merlin draws in the background.
    press(app, 'P', {VK_CONTROL});
    press(app, VK_OEM_5, {VK_CONTROL});
    expect(!app.workbench.renderer()->can_pause() && !app.workbench.renderer()->can_stop() &&
               !app.workbench.renderer()->paused() && !app.workbench.renderer()->stopped(),
           "a renderer that cannot be paused goes on");

    // A flag in the menu, and a number in the dialog.
    const auto close_dialog = [&](const char* button) {
        click(app, button);
        app.dispatch_input();
        expect(app.renderer_dialog->is_open() == (std::string_view(button) == "renderer-apply"),
               "the dialog closes when it should");
        app.settle();
    };
    const std::string flag = storm ? "Enable Tiny Prim Culling" : "GPU Gaussian execution";
    const auto before = renderer_setting(app, flag).first;
    for (const auto& setting : app.workbench.renderer()->settings())
        if (setting.name == flag) choose(app, menu, "settings", setting.key.GetString());
    expect(renderer_setting(app, flag).first != before, "the menu changes a setting");
    choose(app, menu, "settings", "more");
    expect(app.frame(), "the dialog presents");
    const std::string number = storm ? "Maximum number of lights" : "Forward exposure (EV)";
    const auto initial = renderer_setting(app, number).first;
    type_setting(app, number, L"1");
    close_dialog("renderer-apply");
    expect(renderer_setting(app, number).first == (storm ? workbench::SettingValue(1) : workbench::SettingValue(1.f)),
           "the dialog changes a setting");
    if (!storm) {
        // One EV more doubles the light.
        const auto linear = [](int value) { return std::pow((value / 255. + 0.055) / 1.055, 2.4); };
        const auto lit = still_image(app);
        const auto ratio = linear(at(lit, -0.5, 0)[0]) / linear(at(color, -0.5, 0)[0]);
        expect(std::abs(ratio - 2) < 0.1, "a setting changes the image");
        // Merlin keeps what it had, and the person is told.
        type_setting(app, "Forward debug view", L"nothing such");
        close_dialog("renderer-apply");
        expect(renderer_setting(app, "Forward debug view").first == workbench::SettingValue(std::string("none")) &&
                   app.message->read().find("Forward debug view") != std::string::npos,
               "a value that the renderer refuses is reported");
        app.hgi.take_errors(); // Merlin's warning about it.
    }
    // Another stage keeps them.
    require(app.workbench, workbench::ReopenStage{});
    app.settle();
    expect(app.frame() && renderer_setting(app, number).first != initial && renderer_setting(app, flag).first != before,
           "the next stage has the same settings");
    click(app, "renderer-defaults");
    app.dispatch_input();
    close_dialog("renderer-accept");
    expect(renderer_setting(app, number).first == initial && renderer_setting(app, flag).first == before,
           "the dialog restores the defaults");
    expect(still_image(app).pixels == color.pixels, "the defaults restore the image");
    expect_no_errors(app, "with other settings");

    require(app.workbench, workbench::OpenStage{options.stage, options.camera});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    app.show_time();
    expect(app.frame(), "the former stage presents again");
    std::filesystem::remove_all(directory);
}

// Another renderer takes over in the open window, and the first one comes back as it was. One that does not work changes
// nothing. The test renderer is always there, and Merlin if it is installed.
void check_switching(Application& app) {
    const auto own = app.viewport.id();
    const pxr::TfToken test("KumiTestRendererPlugin"), broken("KumiUnsupportedRendererPlugin"),
        merlin("HdMerlinRendererPlugin");
    const std::string menu = "view-menus-renderer";
    const auto choices = app.workbench.renderer()->choices();
    const auto has = [&](const pxr::TfToken& id) {
        return std::ranges::count(choices, id, &workbench::RendererChoice::id) == 1;
    };
    expect(has(own) && has(test) && has(broken), "the renderers are listed");
    const auto playing = app.workbench.playing();
    const auto selection = app.workbench.selection();
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
    // A setting that must survive, and an output that the next renderer does not have.
    const std::string flag = own == hydra::storm() ? "Enable Tiny Prim Culling" : "GPU Gaussian execution";
    const auto initial = std::get<bool>(renderer_setting(app, flag).first);
    for (const auto& setting : app.workbench.renderer()->settings())
        if (setting.name == flag) require(app.workbench, workbench::SetRendererSettings{{{setting.key, !initial}}});
    const auto before = still_image(app);
    require(app.workbench, workbench::ShowOutput{pxr::TfToken("depth")});
    app.settle();
    for (int i = 0; i < 3; ++i) app.frame(); // Some of them are still in flight.

    choose(app, menu, test.GetString());
    expect(app.viewport.id() == test && app.workbench.display().output == "color" && app.message->read().empty(),
           "a menu switches the renderer, which shows color");
    // Until it has drawn, nobody can take the former image for its own.
    expect(!app.viewport.can_pick() && !app.viewport.read() && !app.observer.session()->state.frame,
           "another renderer has no image at first");
    expect(app.frame(), "another renderer presents");
    const auto image = app.viewport.read();
    const auto grey = encode_srgb(1 / 40., 1 / 40., 1 / 40.);
    expect(image && close(Color{image->pixels[0], image->pixels[1], image->pixels[2]}, grey),
           "the image is of the other renderer");
    const auto session = app.observer.session();
    expect(app.observer.presentation()->renderer == test && session->renderer->id == test &&
               session->renderer->settings == app.workbench.renderer()->settings(),
           "observations name the renderer in use");
    require(app.workbench, workbench::ShowHeadsUp{});
    app.settle();
    expect(app.frame() && take(app.runtime->semantic("hud-renderer")).name.starts_with("Hydra: Test Renderer\n"),
           "the heads-up display names the renderer in use");
    require(app.workbench, without_heads_up);
    app.settle();
    // The dialog has the settings of this one.
    choose(app, menu, "settings", "more");
    expect(app.frame(), "the dialog of another renderer presents");
    type_setting(app, "Whole number", L"-12");
    click(app, "renderer-accept");
    app.dispatch_input();
    expect(renderer_setting(app, "Whole number").first == workbench::SettingValue(-12),
           "the dialog changes the settings of the renderer in use");
    expect_no_errors(app, "with another renderer");

    // It does not start, and the one in use goes on with the image that it has.
    const auto instances = app.viewport.instances();
    choose(app, menu, broken.GetString());
    expect(app.viewport.id() == test && app.viewport.instances() == instances &&
               app.message->read().find(broken.GetString()) != std::string::npos,
           "a renderer that does not start is reported");
    expect(!app.hgi.take_errors().empty(), "OpenUSD says why it did not start");
    expect(app.frame() && app.changed && app.viewport.can_pick(), "the former renderer goes on");

    if (own == hydra::storm() && has(merlin)) {
        require(app.workbench, workbench::SelectPrims{});
        choose(app, menu, merlin.GetString());
        expect(app.viewport.id() == merlin, "Merlin takes over");
        app.settle();
        check_frame(app, initial_size);
        check_merlin_transfers(app);
        require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
        expect_no_errors(app, "with Merlin after others");
    }

    choose(app, menu, own.GetString());
    expect(app.viewport.id() == own && std::get<bool>(renderer_setting(app, flag).first) != initial,
           "the first renderer has kept its settings");
    expect(still_image(app).pixels == before.pixels, "the first renderer draws as before, with the highlight");
    for (const auto& setting : app.workbench.renderer()->settings())
        if (setting.name == flag) require(app.workbench, workbench::SetRendererSettings{{{setting.key, initial}}});
    expect_no_errors(app, "after switching the renderer");
    require(app.workbench, workbench::SelectPrims{selection});
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    check_frame(app, initial_size);
}

// A renderer that improves its image over many frames is paused and stopped, and has settings of every type. It is that
// of the tests, whose grey says how many of its 40 samples it took.
void check_background_renderer(const Options& options) {
    Application app(options);
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    app.window.poll(false);
    expect_validation(app);
    const auto samples = [&] {
        const auto image = app.viewport.read();
        for (int i = 0; i <= 40; ++i)
            if (close(Color{image->pixels[0], image->pixels[1], image->pixels[2]},
                      encode_srgb(i / 40., i / 40., i / 40.)))
                return i;
        throw std::runtime_error("Smoke test: the image is not one of the renderer's");
    };
    const auto named = [&](const char* text) {
        require(app.workbench, workbench::ShowHeadsUp{{.gpu = true}});
        app.show_report();
        const auto result = take(app.runtime->semantic("hud-renderer")).name;
        const auto figures = take(app.runtime->semantic("hud-figures")).name;
        std::cout << result << '\n' << figures << '\n';
        require(app.workbench, without_heads_up);
        app.settle();
        return result.starts_with(text) &&
               figures.find("Samples done: " + std::to_string(samples())) != std::string::npos;
    };
    expect(app.frame() && samples() == 1 && app.changed, "the image improves over many frames");
    expect(app.frame() && samples() == 2 && named("Hydra: Test Renderer\n"), "each frame has another sample");

    // While it is paused, the window rests with the image that it has.
    choose(app, "view-menus-renderer", "pause");
    app.settle();
    expect(app.frame() && !app.changed, "a paused renderer needs no more frames");
    const auto paused = samples();
    expect(app.frame() && samples() == paused && named("Hydra: Test Renderer (paused)\n"), "a paused image stays");
    press(app, 'P', {VK_CONTROL});
    expect(app.frame() && samples() == paused + 1 && app.changed, "it goes on from there");

    press(app, VK_OEM_5, {VK_CONTROL});
    expect(app.frame() && !app.changed, "a stopped renderer needs no more frames");
    const auto stopped = samples();
    expect(app.frame() && samples() == stopped && named("Hydra: Test Renderer (stopped)\n"), "a stopped image stays");
    choose(app, "view-menus-renderer", "stop");
    expect(app.frame() && samples() < stopped, "it starts again");
    // Another view starts it by itself.
    press(app, VK_OEM_5, {VK_CONTROL});
    expect(app.frame() && app.viewport.stopped(), "it stops again");
    require(app.workbench, workbench::ZoomCamera{0.5});
    expect(app.frame() && samples() == 1 && !app.viewport.stopped() && app.changed, "a moved camera starts it");
    for (int i = 0; i < 60 && app.changed; ++i) app.frame();
    expect(!app.changed && samples() == 40, "the image converges");

    // Every type of setting, from the dialog to the renderer.
    choose(app, "view-menus-renderer", "settings", "more");
    click(app, renderer_setting(app, "Flag").second);
    app.dispatch_input();
    type_setting(app, "Whole number", L"-12");
    type_setting(app, "Whole number from zero", L"7");
    type_setting(app, "Real number", L"0.7");
    type_setting(app, "Text", L"\x3042");
    click(app, "renderer-apply");
    app.dispatch_input();
    const auto has = [&](const char* name, const workbench::SettingValue& value) {
        return renderer_setting(app, name).first == value;
    };
    const auto all = [&] {
        return has("Flag", true) && has("Whole number", -12) && has("Whole number from zero", 7) &&
               has("Real number", 0.7f) && has("Text", std::string("\xe3\x81\x82"));
    };
    expect(all(), "the dialog sets every type of setting");
    type_setting(app, "Whole number from zero", L"-1");
    type_setting(app, "Real number", L"3");
    click(app, "renderer-apply");
    app.dispatch_input();
    expect(all() && !app.message->read().empty(), "one wrong value changes nothing");
    click(app, "renderer-cancel");
    app.dispatch_input();

    // Another stage gets a renderer that has the settings and runs.
    require(app.workbench, workbench::PauseRenderer{});
    require(app.workbench, workbench::ReopenStage{});
    app.settle();
    expect(app.frame() && all() && !app.viewport.paused() && samples() == 1, "the next stage is drawn anew");
    expect_no_errors(app, "with a renderer in the background");
    std::cout << "Smoke test passed\n";
}

// A change on the stage reaches the screen: the ground goes away.
void check_stage_change(Application& app) {
    const auto stage = app.workbench.stage();
    const auto ground = stage->GetPrimAtPath(pxr::SdfPath("/World/Ground"));
    stage->SetEditTarget(stage->GetSessionLayer());
    const auto revision = app.workbench.revision();
    ground.SetActive(false);
    app.changed = false;
    app.settle();
    expect(app.changed && app.workbench.revision() == revision + 1, "a change on the stage asks for a frame");
    win32::Capture capture;
    expect(app.frame(&capture), "a changed stage presents");
    expect(!close(viewport_pixel(app, capture, 0.5, 0.9), fixture_color(0, -0.8, 0)), "the change is shown");
    ground.SetActive(true);
    app.settle();
}

// Observing everything in every frame costs the frames nothing, and tells which frame first showed a change.
void check_observations(Application& app, bool merlin) {
    using Why = inspection::Unavailable::Why;
    const auto& observer = app.observer;
    const pxr::SdfPath object("/World/Object"), points("/World/Object.points");
    std::uint64_t last = 0;
    std::set<std::string> matrices;
    const auto observe = [&] {
        const auto session = observer.session();
        const auto presentation = observer.presentation();
        expect(session && session->state.frame && session->view && session->renderer && observer.stage() &&
                   observer.prims() && observer.properties(object) && observer.value(points) &&
                   observer.metadata(object) && observer.layers(object) && observer.composition(object) &&
                   observer.diagnostics() && observer.hydra_scenes() && observer.hydra_prims() &&
                   observer.hydra_sources({.prim = object}) && observer.debug_flags(),
               "everything can be observed between two frames");
        const auto& frame = *session->state.frame;
        expect(frame.id == app.presenter.counters().frames && frame.revision == app.workbench.revision() &&
                   frame.first <= frame.id && frame.width == app.request.extent.width &&
                   frame.height == app.request.extent.height,
               "an observation names the last frame");
        expect(presentation && presentation->frames == frame.id && presentation->renderer == app.renderer &&
                   presentation->transfers.operator bool() == merlin,
               "the presentation is observed, with the transfers that Merlin reports");
        if (!merlin)
            expect(presentation->transfers.unavailable().why == Why::unsupported, "what Storm does not report is said");
        expect(presentation->timings.operator bool(), "the last completed frame has its times");
        const auto& times = *presentation->timings;
        expect(times.frame + win32::Presenter::frames_in_flight == frame.id && times.frame > last,
               "the times name the frame that completed");
        expect(times.cpu_render && times.gpu_span && times.gpu_copy && times.gpu_ui && times.cpu_idle_wait == 0 &&
                   times.gpu_renderer.operator bool() == merlin && times.cpu_renderer.operator bool() == merlin,
               "the times are those that were measured, and no frame waits for the device to become idle");
        last = times.frame;
        // What Hydra passed on for this frame, and not for another one.
        const auto matrix = observer.hydra_value({.prim = object, .source = {"xform", "matrix"}});
        expect(matrix && matrix->type == "GfMatrix4d" && matrix->rows.size() == 4 &&
                   matrix->state.frame->id == frame.id,
               "a value in Hydra can be observed");
        matrices.insert(matrix->rows[3].value);
    };
    const auto step = [&] {
        app.workbench.advance(1.0 / 60);
        app.window.poll(false);
        expect(app.frame(), "an observed frame presents");
    };
    for (std::uint32_t i = 0; i < win32::Presenter::frames_in_flight; ++i) step();
    std::optional<RendererTransfers> transfers;
    if (merlin) transfers = merlin_transfers(app);
    const auto before = app.presenter.counters();
    const auto copies = app.viewport.copies().count;
    for (int i = 0; i < 60; ++i) {
        step();
        observe();
    }
    const auto after = app.presenter.counters();
    expect(after.frames == before.frames + 60 && after.capture_readbacks == before.capture_readbacks &&
               after.swapchains == before.swapchains && app.viewport.copies().count == copies + 60,
           "observing adds no frame, no copy and no readback");
    if (merlin) check_merlin_copies(app, *transfers, 60);
    expect(matrices.size() > 30, "a value in Hydra follows the time");
    const auto nowhere = observer.hydra_sources({.prim = pxr::SdfPath("/Nowhere")});
    expect(!nowhere && nowhere.unavailable().why == Why::missing, "Hydra has nothing at a path without a prim");
    // Every scene index of the chain can be asked, also those that the panel does not show at first.
    const auto scenes = observer.hydra_scenes();
    std::cout << "Hydra's scene indices: " << scenes->total << '\n';
    for (const auto& entry : scenes->rows)
        expect(observer.hydra_prims({.index = entry.key}) &&
                   observer.hydra_sources({.index = entry.key}).operator bool(),
               "every scene index can be observed");

    const auto stage = app.workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    const auto ground = stage->GetPrimAtPath(pxr::SdfPath("/World/Ground"));
    const auto shown = app.presenter.counters().frames;
    ground.SetActive(false);
    const auto unsettled = observer.stage();
    expect(!unsettled && unsettled.unavailable().why == Why::outdated, "an unsettled change is not mixed in");
    expect(!observer.hydra_prims(), "Hydra is not asked about a stage that it has not seen");
    app.settle();
    expect(!observer.hydra_prims(), "Hydra is not asked before a frame has passed the change on");
    const auto settled = observer.stage();
    expect(settled && settled->state.frame->id == shown && settled->state.frame->revision < settled->state.revision,
           "an observation tells that a change is not on the screen yet");
    for (int i = 0; i < 3; ++i) expect(app.frame(), "a changed stage presents");
    const auto later = observer.stage();
    expect(observer.hydra_prims().operator bool(), "Hydra can be asked again after a frame");
    expect(later && later->state.frame->id == shown + 3 && later->state.frame->first == shown + 1 &&
               later->state.frame->revision == later->state.revision,
           "an observation names the frame that first showed a change");
    ground.SetActive(true);
    app.settle();

    // What went wrong is kept with the command that it belongs to.
    const auto told = app.log.last();
    app.requested.push_back(workbench::SelectPrims{{pxr::SdfPath("/Nowhere")}});
    app.execute_requested();
    const auto messages = observer.diagnostics(told);
    expect(messages && messages->rows.size() == 1 && messages->rows[0].command == "selection.set" &&
               messages->rows[0].source == Origin::command && messages->rows[0].frame == shown + 3 &&
               messages->rows[0].revision == app.workbench.revision(),
           "a refusal can be observed");
}

// The File menu opens another stage and reads it again from disk, with a new renderer, while frames are in flight.
void check_opening(Application& app, const Options& options) {
    // The fixture without its ground, and then with it.
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-\u3042-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto path = directory / "other.usda";
    const auto whole = read_file(path_of(options.stage));
    auto part = whole;
    const std::string ground = "def Mesh \"Ground\"";
    part.replace(part.find(ground), ground.size(), "def Scope \"Ground\"");
    const auto write = [&](const std::string& text) { std::ofstream(path, std::ios::binary) << text; };
    write(part);

    const auto presents = [&] {
        app.settle();
        expect(app.frame(), "a frame presents after a menu's command");
    };
    const auto open = [&] {
        choose(app, "menus-file", "open");
        presents();
    };
    const auto reopen = [&] {
        choose(app, "menus-file", "reopen");
        presents();
    };
    const auto original = app.workbench.stage();
    const auto choose = std::exchange(app.choose_stage, [] { return std::nullopt; });
    open();
    expect(app.workbench.stage() == original && app.message->read().empty(), "a cancelled dialog changes nothing");
    app.choose_stage = [&] { return directory / "missing.usda"; };
    press(app, 'O', {VK_CONTROL});
    presents();
    expect(app.workbench.stage() == original && app.message->read().find("missing.usda") != std::string::npos,
           "a failure is shown and keeps the stage");
    app.choose_stage = [&] { return path; };
    open();
    expect(app.workbench.stage() != original && app.rendered == app.workbench.stage() && app.message->read().empty(),
           "the chosen stage opens");
    expect(GetWindowTextLengthW(app.window.handle()) == int(std::wstring(L"other.usda - KumiUSD").size()),
           "the title names the stage");
    win32::Capture capture;
    require(app.workbench,
            workbench::OpenStage{app.workbench.stage()->GetRootLayer()->GetIdentifier(), pxr::SdfPath("/Camera")});
    expect(app.frame(&capture), "the other stage presents");
    expect(close(viewport_pixel(app, capture, 0.5, 0.9), encode_srgb(1, 0.3, 0.02)),
           "without its ground, the stage shows what lies behind");

    write(whole);
    // OpenUSD compares modification times in whole seconds on Windows.
    std::filesystem::last_write_time(path, std::filesystem::last_write_time(path) + std::chrono::seconds(2));
    reopen();
    expect(app.message->read().empty() && app.workbench.scene_camera() == pxr::SdfPath("/Camera"),
           "reopening keeps the camera");
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
    press(app, 'R', {VK_CONTROL, VK_SHIFT});
    presents();
    expect(!app.message->read().empty(), "a stage that is gone cannot be reopened");
    check_frame(app, initial_size);

    app.choose_stage = choose;
    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    check_frame(app, initial_size);
}

// The Edit menu loads and unloads the selected prim, and the File menu reads the layers again, in the same renderer.
void check_loading(Application& app, const Options& options) {
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-loading-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    // The fixture's scene as a payload, first without its ground and then with it.
    const auto whole = read_file(path_of(options.stage));
    auto part = whole;
    const std::string ground = "def Mesh \"Ground\"";
    part.replace(part.find(ground), ground.size(), "def Scope \"Ground\"");
    const auto world = directory / "world.usda", root = directory / "root.usda";
    const auto write = [](const std::filesystem::path& path, const std::string& text) {
        std::ofstream(path, std::ios::binary) << text;
    };
    write(world, part);
    write(root, "#usda 1.0\ndef \"Camera\" (references = @./world.usda@</Camera>) {}\n"
                "def \"World\" (payload = @./world.usda@</World>) {}\n");
    const auto name = root.u8string();
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    const auto shows = [&](const Color& color) {
        app.dispatch_input();
        app.settle();
        win32::Capture capture;
        expect(app.frame(&capture), "a frame presents while loading");
        return close(viewport_pixel(app, capture, 0.5, 0.9), color, 3); // A highlight is rounded.
    };
    expect(shows(encode_srgb(1, 0.3, 0.02)), "without its ground, the payload shows what lies behind");
    expect(!app.loadable->read(), "without a selection, there is nothing to load");
    click(app, "menus-edit");
    app.dispatch_input();
    expect(app.frame(), "the Edit menu presents");
    click(app, "menus-edit-menu-item-unload");
    app.dispatch_input();
    expect(app.workbench.stage()->GetPrimAtPath(pxr::SdfPath("/World")).IsLoaded(), "a disabled item does nothing");
    press(app, VK_ESCAPE, {});
    expect(app.open_menu->read().empty(), "Escape closes the Edit menu");

    click(app, "prims-item-/World");
    app.dispatch_input();
    app.settle();
    expect(app.frame() && app.loadable->read(), "a prim with a payload can be unloaded");
    const auto stage = app.workbench.stage();
    choose(app, "menus-edit", "unload");
    expect(shows(fixture_color(0, 0.9, 0)), "an unloaded payload disappears");
    choose(app, "menus-edit", "load");
    expect(shows(highlighted_color(app, 1, 0.3, 0.02)), "a loaded payload appears, still selected");

    expect(!app.visibility_set->read(), "there is no visibility to remove from the session");
    click(app, authoring::table_cell_id("prims", "/World", "vis"));
    expect(shows(fixture_color(0, 0.9, 0)) && app.visibility_set->read(), "a click in the prim tree hides a prim");
    choose(app, "menus-edit", "remove_visibility");
    expect(shows(highlighted_color(app, 1, 0.3, 0.02)) && !app.visibility_set->read(),
           "the Edit menu removes the session's visibility");

    write(world, whole);
    // OpenUSD compares modification times in whole seconds on Windows.
    std::filesystem::last_write_time(world, std::filesystem::last_write_time(world) + std::chrono::seconds(2));
    press(app, 'R', {VK_CONTROL});
    expect(shows(highlighted_color(app, 0.05, 0.4, 0.1)), "reloading shows what is on disk");
    require(app.workbench, workbench::SelectPrims{});
    choose(app, "menus-file", "reload");
    app.settle();
    expect(app.workbench.stage() == stage && app.rendered == stage && app.message->read().empty(),
           "reloading keeps the stage");
    check_frame(app, initial_size);

    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
}

// The properties let a person switch a variant, here one that hides the ground.
void check_variants(Application& app, const Options& options) {
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-variants-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    std::filesystem::copy_file(path_of(options.stage), directory / "world.usda");
    const auto root = directory / "root.usda";
    std::ofstream(root, std::ios::binary) << R"(#usda 1.0
def "Camera" (references = @./world.usda@</Camera>) {}
def "World" (
    references = @./world.usda@</World>
    variants = {
        string ground = "shown"
    }
    prepend variantSets = "ground"
) {
    variantSet "ground" = {
        "hidden" {
            over "Ground" (active = false) {}
        }
        "shown" {}
    }
}
)";
    const auto name = root.u8string();
    require(app.workbench, workbench::OpenStage{std::string(name.begin(), name.end()), pxr::SdfPath("/Camera")});
    const auto choose = [&](const char* option) {
        const std::string box = "variant-/World-ground";
        for (const auto& id : {box, box + "-option-" + option}) {
            click(app, id);
            app.dispatch_input();
            app.settle();
            expect(app.frame(), "a list of variants presents");
        }
    };
    const auto shows = [&](const Color& color) {
        win32::Capture capture;
        expect(app.frame(&capture), "a frame presents after a variant is chosen");
        return close(viewport_pixel(app, capture, 0.5, 0.9), color, 3);
    };
    app.settle();
    expect(app.frame(), "the stage with variants presents");
    click(app, "prims-item-/World");
    app.dispatch_input();
    app.settle();
    expect(shows(highlighted_color(app, 0.05, 0.4, 0.1)), "the ground is shown at first");
    choose("hidden");
    expect(shows(highlighted_color(app, 1, 0.3, 0.02)), "without its ground, the stage shows what lies behind");
    choose("(reset)");
    expect(shows(highlighted_color(app, 0.05, 0.4, 0.1)) && app.message->read().empty(),
           "a reset shows what the files say");

    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
    check_frame(app, initial_size);
    std::filesystem::remove_all(directory);
}

// What a person does with a stage that they do not know yet: open it, search for a prim, select it, read its properties
// and look at it. Only input to the window, so every part of the application takes part.
// The window leaves out the panels, and brings them back as they were.
void check_viewer_mode(Application& app) {
    const auto shown = [&](const char* id) { return bool(app.runtime->semantic(id)); };
    const auto presents = [&] {
        app.dispatch_input();
        app.settle();
        expect(app.frame(), "the viewer-only mode presents");
    };
    const auto selection = app.workbench.selection();
    const auto playing = app.workbench.playing();
    require(app.workbench, workbench::SetPlaying{false});
    presents();
    const auto before = app.request.content;
    choose(app, "menus-window", "viewer");
    presents();
    const auto alone = app.request.content;
    expect(app.viewer_only->read() && !shown("prim-search") && !shown("properties") && !shown("inspector") &&
               !shown("status-path"),
           "the Window menu hides the panels");
    expect(shown("play") && shown("menus-file") && shown("view-menus-camera"), "the menus and the timeline stay");
    expect(alone.origin.x == 0 && alone.size.width * app.window.scale() == app.presenter.extent().width &&
               alone.size.height > before.size.height + 100,
           "the scene takes the place of the panels");
    // What needs the panels waits for them, and everything else works.
    require(app.workbench, workbench::SelectPrims{});
    presents();
    require(app.workbench, workbench::SelectPrims{{pxr::SdfPath("/World/Object")}});
    presents();
    press(app, 'F', {});
    presents();
    const auto framed = view_of(app.workbench);
    press(app, 'J', {});
    presents();
    expect(view_of(app.workbench) != framed, "J returns to the view before the framing");
    press(app, 'J', {});
    presents();
    expect(view_of(app.workbench) == framed, "J a second time returns to the framed view");
    press(app, 'J', {});
    presents();
    press(app, VK_F11, {});
    presents();
    const auto after = app.request.content;
    expect(!app.viewer_only->read() && after.origin.x == before.origin.x && after.origin.y == before.origin.y &&
               after.size.width == before.size.width && after.size.height == before.size.height,
           "F11 brings the panels back in their sizes");
    expect(shown("prims-item-/World/Object") && shown("properties") && shown("status-path"),
           "the panels show what was selected without them");
    // The scene debugger is one of the panels, so opening it brings them back.
    press(app, VK_F11, {});
    presents();
    choose(app, "menus-window", "scene");
    presents();
    expect(!app.viewer_only->read() && shown("scene-prims"), "the scene debugger opens with the panels");
    choose(app, "menus-window", "scene");
    presents();
    expect(app.message->read().empty(), "nothing went wrong without the panels");
    require(app.workbench, workbench::SelectPrims{selection});
    require(app.workbench, workbench::ExpandPrim{pxr::SdfPath("/World"), false}); // The selection expanded it.
    require(app.workbench, workbench::SetPlaying{playing});
    app.settle();
    expect_no_errors(app, "with the scene alone");
}

void check_workflow(Application& app, const Options& options) {
    const auto window = app.window.handle();
    const auto original = std::exchange(app.choose_stage, [&] { return path_of(options.stage); });
    const auto presents = [&](win32::Capture* capture = nullptr) {
        app.dispatch_input();
        app.settle();
        expect(app.frame(capture), "a step of the workflow presents");
    };
    const auto shows = [&](const Color& color) {
        win32::Capture capture;
        presents(&capture);
        return close(viewport_pixel(app, capture, 0.5, 0.5), color);
    };
    const auto ground = fixture_color(0, -1, 0);

    const auto stage = app.workbench.stage();
    choose(app, "menus-file", "open");
    presents();
    expect(app.workbench.stage() != stage && app.workbench.selection().empty() && !app.workbench.playing(),
           "the menu opens the stage anew");
    expect(shows(ground), "the whole stage is in view, with its ground in the middle");

    click(app, "prim-search");
    for (const wchar_t unit : std::wstring(L"object")) SendMessageW(window, WM_CHAR, unit, 1);
    presents();
    expect(app.workbench.prim_rows()->matches == 1, "the search finds the prim");
    click(app, "prims-item-/World/Object");
    presents();
    expect(app.workbench.selection() == pxr::SdfPathVector{pxr::SdfPath("/World/Object")}, "a click selects the match");
    expect(take(app.runtime->semantic("property-summary")).name == "/World/Object" &&
               take(app.runtime->semantic(authoring::table_cell_id("properties", "doubleSided", "value"))).value ==
                   "false",
           "the properties are those of the selected prim");

    press(app, 'F', {});
    {
        win32::Capture capture;
        presents(&capture);
        expect(app.renderer == hydra::storm() ||
                   close(viewport_pixel(app, capture, 0.5, 0.5), encode_srgb(1, 0.3, 0.02)) && app.changed,
               "a moving camera does without the highlight that is slow");
        presents(&capture);
        expect(close(viewport_pixel(app, capture, 0.5, 0.5), highlighted_color(app, 1, 0.3, 0.02), 3),
               "F brings the selected prim to the middle, highlighted");
    }
    click(app, "prim-search");
    press(app, VK_ESCAPE, {});
    presents();
    expect(app.workbench.prim_rows()->search.empty() && app.runtime->semantic("prims-item-/World/Object"),
           "without the search, the tree still shows the selected prim");
    choose(app, "view-menus-camera", "reset");
    expect(shows(ground) && app.workbench.selection().size() == 1, "a reset shows the whole stage again");
    expect(app.message->read().empty(), "nothing went wrong");

    app.choose_stage = original;
    require(app.workbench, workbench::OpenStage{options.stage, pxr::SdfPath("/Camera")});
    require(app.workbench, workbench::SetPlaying{true});
    app.settle();
}

// The free camera frames the fixture: its large ground is in the middle, and nothing is at the upper corners.
void check_free_camera(Options options) {
    options.camera = {};
    Application app(options);
    require(app.workbench, without_heads_up);
    app.settle();
    app.window.poll(false);
    win32::Capture capture;
    expect(app.frame(&capture), "the free camera's view presents");
    expect(close(viewport_pixel(app, capture, 0.5, 0.5), fixture_color(0, -1, 0)), "the free camera sees the stage");
    expect(close(viewport_pixel(app, capture, 0.97, 0.03), fixture_color(0, 0.9, 0)), "the stage fits the view");

    // The panel for the camera lies over the view, whose middle still takes the wheel.
    choose(app, "view-menus-camera", "adjust");
    app.settle();
    expect(app.frame(&capture) && bool(app.runtime->semantic("camera-near")), "the Camera menu opens the panel");
    const auto text = [&](const char* field) { return take(app.runtime->semantic(field)).value.value_or(""); };
    const auto near_text = text("camera-near");
    expect(text("camera-fov") == "60" && !near_text.empty(), "the panel shows the camera");
    auto at = center(app, "viewport");
    ClientToScreen(app.window.handle(), &at);
    SendMessageW(app.window.handle(), WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(at.x, at.y));
    app.dispatch_input();
    app.settle();
    expect(text("camera-near") != near_text, "the panel follows the camera");
    choose(app, "view-menus-camera", "reset");
    // The renderer clips what lies behind the far plane.
    click(app, "camera-far-given");
    app.dispatch_input();
    app.settle();
    expect(app.workbench.display().clipping.far_plane.has_value(), "the panel gives the far plane");
    expect(app.frame(&capture) && close(viewport_pixel(app, capture, 0.5, 0.5), fixture_color(0, -1, 0)),
           "a plane that is given where it was changes nothing");
    require(app.workbench, workbench::SetClipping{{.far_plane = 0.5}});
    app.settle();
    expect(app.frame(&capture) && close(viewport_pixel(app, capture, 0.5, 0.5), fixture_color(0, 0.9, 0)),
           "nothing is drawn behind the far plane");
    require(app.workbench, workbench::SetClipping{});
    app.settle();
    // The ground ends above the middle, and further up through a narrower lens.
    expect(app.frame(&capture) && close(viewport_pixel(app, capture, 0.5, 0.35), fixture_color(0, 0.9, 0)),
           "the ground ends below here");
    require(app.workbench, workbench::SetFieldOfView{32});
    app.settle();
    expect(app.frame(&capture) && close(viewport_pixel(app, capture, 0.5, 0.35), fixture_color(0, -1, 0)),
           "the renderer takes the field of view");
    require(app.workbench, workbench::SetFieldOfView{});

    // Locked, the ratio shows by a mask beside the camera's part of the view, with what else is chosen on its edge.
    require(app.workbench, workbench::LockAspect{0.5});
    app.settle();
    expect(app.frame(&capture), "the view with a mask presents");
    const auto view = app.request.content.size;
    const double edge = 0.5 - 0.25 * view.height / view.width, pixel = 1 / (view.width * app.window.scale());
    const Color mask{26, 26, 26};
    expect(close(viewport_pixel(app, capture, 0.97, 0.03), mask) &&
               close(viewport_pixel(app, capture, edge - 3 * pixel, 0.9), mask) &&
               close(viewport_pixel(app, capture, edge + 3 * pixel, 0.9), fixture_color(0, 0.9, 0)),
           "the mask ends where the camera's part of the view begins");
    require(app.workbench, workbench::ShowCameraGuides{{workbench::CameraMask::partial, true, true, false}});
    app.settle();
    expect(app.frame(&capture), "the view with a partial mask presents");
    const auto dimmed = viewport_pixel(app, capture, 0.97, 0.9), clear = viewport_pixel(app, capture, 0.5, 0.9);
    expect(dimmed != clear && !close(dimmed, mask), "the stage shows through a partial mask");
    const auto reticle = viewport_pixel(app, capture, 1 - edge - 5 / view.width, 0.5);
    expect(reticle[2] > 150 && reticle[0] < 60, "the reticles lie inside of the edge");
    require(app.workbench, workbench::ShowCameraGuides{});
    require(app.workbench, workbench::LockAspect{});
    click(app, "camera-panel-close");
    app.dispatch_input();
    app.settle();
    expect(app.frame() && !app.camera_panel->open().read(), "the panel closes");
    expect_no_errors(app, "with the free camera");
}

// An agent outside of the window, as kumi-usd-mcp connects one, while the window goes on as it does for a person.
class AgentClient {
public:
    // Connects at the name that the application has then.
    explicit AgentClient(Application& app) : app_(app) {}

    pxr::JsObject operator()(const std::string& tool, const pxr::JsObject& arguments = {}) {
        using pxr::JsObject, pxr::JsValue;
        const auto line = automation::write_line(JsObject{
            {"jsonrpc", JsValue("2.0")},
            {"id", JsValue(1)},
            {"method", JsValue("tools/call")},
            {"params", JsObject{{"name", JsValue(tool)},
                                {"arguments", arguments},
                                {"_meta", JsObject{{"io.modelcontextprotocol/protocolVersion",
                                                    JsValue(std::string(kumihimo::agent_rpc::mcp::protocol_version))},
                                                   {"io.modelcontextprotocol/clientCapabilities", JsObject{}}}}}}});
        auto reply = std::async(std::launch::async, [&] {
            std::istringstream in(line + '\n');
            std::ostringstream out;
            kumihimo::agent_rpc::mcp::relay(agent::address(app_.agents_name), in, out);
            return out.str();
        });
        while (reply.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready) { // Turns of the main loop.
            app_.window.poll(false);
            app_.dispatch_input();
            app_.settle();
            app_.answer_agents();
            if (app_.changed) app_.frame();
        }
        return automation::read_line(reply.get()).at("result").GetJsObject().at("structuredContent").GetJsObject();
    }

private:
    Application& app_;
};

// A text of an agent's reply. Empty without one.
std::string told(const pxr::JsObject& reply, const char* member) {
    return reply.contains(member) ? reply.at(member).GetString() : std::string();
}

// An agent connects from outside, and a person grants and approves with the mouse.
void check_agent(Application& app) {
    using pxr::JsObject, pxr::JsValue;
    app.agents_name = "test-" + std::to_string(GetCurrentProcessId());
    AgentClient call(app);
    expect(told(call("observe_session"), "reason") == "not_running", "no agent can connect at first");
    choose(app, "menus-agent", "listen");
    expect(app.connection && app.frame(), "the menu lets agents connect");
    expect(told(call("observe_session"), "reason") == "not_permitted", "an agent may do nothing at first");
    const auto time = app.workbench.time();
    const auto to = [](double value) {
        return JsObject{{"command", JsValue("time.set")}, {"arguments", JsObject{{"time", JsValue(value)}}}};
    };
    expect(told(call("command_run", to(time + 1)), "outcome") == "refused" && app.workbench.time() == time,
           "an agent without permission changes nothing");
    for (const char* id : {"agent-reads", "agent-view-state-option-ask"}) {
        click(app, id);
        app.dispatch_input();
        expect(app.frame(), "a frame after a permission presents");
    }
    expect(app.workbench.permissions() ==
               workbench::Permissions{.read = true, .view_state = workbench::Permission::ask},
           "a person grants permissions");
    expect(call("observe_session").contains("time") && !call("observe_presentation").contains("reason"),
           "an agent observes the window");
    expect(call("ui_query").at("nodes").GetJsArray().empty() &&
               told(call("ui_act", {{"command", JsValue("app.quit")}}), "status").empty() && !app.window.closed(),
           "an agent neither sees nor operates the user interface");
    expect(told(call("command_run", to(time + 1)), "outcome") == "waiting" && app.workbench.time() == time,
           "a request waits for a person");
    std::this_thread::sleep_for(ui::AgentPanel::reading_time);
    expect(app.frame(), "a request presents");
    click(app, "agent-approve");
    app.dispatch_input();
    expect(app.agent.waiting().empty() && app.workbench.time() == time + 1, "an approved request runs");
    expect(told(call("command_result", {{"request", JsValue(1)}}), "outcome") == "succeeded",
           "an agent learns that its request ran");
    choose(app, "menus-agent", "listen");
    expect(!app.connection && told(call("observe_session"), "reason") == "not_running", "the menu ends connections");
    app.workbench.grant({});
    require(app.workbench, workbench::SetTime{time});
    app.show_agents();
    app.settle();
    expect(app.frame(), "a frame without agents presents");
}

// What a person did can be repeated by another run of the application, and leads to the same state.
void check_trace(Options options) {
    const auto trace = std::filesystem::temp_directory_path() /
                       (L"kumi-usd-trace-" + std::to_wstring(GetCurrentProcessId()) + L".jsonl");
    options.trace = trace;
    std::optional<win32::Capture> image;
    std::optional<hydra::View> view;
    pxr::SdfPathVector selection;
    double time = 0;
    std::vector<workbench::RendererSetting> settings;
    {
        Application app(options);
        app.window.poll(false);
        expect(app.frame(), "a recorded frame presents");
        app.workbench.advance(0.5);
        app.settle();
        expect(app.frame(), "a recorded frame presents");
        click(app, "play");
        choose(app, "view-menus-display", "info");
        settings = app.workbench.renderer()->settings();
        const auto flag =
            std::ranges::find_if(settings, [](const auto& each) { return std::holds_alternative<bool>(each.value); });
        expect(flag != settings.end(), "the renderer has a setting that is on or off");
        app.requested.push_back(workbench::SetRendererSettings{{{flag->key, !std::get<bool>(flag->value)}}});
        app.requested.push_back(workbench::SelectPrims{{pxr::SdfPath("/World/Ground")}});
        app.requested.push_back(workbench::FrameSelection{});
        app.execute_requested();
        {
            // An agent in process turns the camera, after a person has agreed, and reads what the window shows.
            using pxr::JsObject, pxr::JsValue;
            automation::Agent agent(app.workbench, app.observer);
            const JsObject orbit{{"command", JsValue("camera.orbit")},
                                 {"arguments", JsObject{{"left", JsValue(20)}, {"up", JsValue(10)}}}};
            app.workbench.grant({.read = true, .view_state = workbench::Permission::ask});
            const auto before = view_of(app.workbench);
            agent.call("command.run", orbit);
            expect(view_of(app.workbench) == before && agent.waiting().size() == 1, "an agent waits for approval");
            expect(agent.decide(agent.waiting().front().id, true).outcome == workbench::Outcome::succeeded &&
                       !(view_of(app.workbench) == before),
                   "an approved agent turns the camera");
            app.settle();
            expect(app.frame(), "a frame after an agent's command presents");
            const auto session = agent.call("observe.session", {});
            const auto presentation = agent.call("observe.presentation", {});
            expect(session.contains("result") && presentation.contains("result") &&
                       session.at("result").GetJsObject().at("frame").GetJsObject().contains("id") &&
                       !session.at("result").GetJsObject().at("renderer").GetJsObject().contains("unavailable") &&
                       presentation.at("result").GetJsObject().at("frames").GetUInt64() > 0,
                   "an agent reads what the window shows");
            app.workbench.grant({});
        }
        app.requested.push_back(workbench::SelectPrims{{pxr::SdfPath("/Nowhere")}});
        app.execute_requested();
        settings = app.workbench.renderer()->settings();
        view = view_of(app.workbench);
        selection = app.workbench.selection();
        time = app.workbench.time();
        image = still_image(app);
        expect(!app.workbench.playing() && time > 0 && app.recorder && !app.recorder->failed(),
               "a session is recorded");
        expect_no_errors(app, "while commands are recorded");
        check_agent(app);
        expect_no_errors(app, "while an agent is connected");
    }
    options.trace.clear();
    const auto entries = automation::read_trace(trace);
    std::filesystem::remove(trace);
    expect(entries.size() == 13 && entries.front().request.source == Source::command_line && entries.front().input &&
               std::get<workbench::UseRenderer>(entries[2].request.command).renderer == options.renderer &&
               entries[9].request.source == Source::person && entries[8].request.source == Source::agent &&
               entries[8].request.approved && entries[8].permission == workbench::Permission::ask &&
               entries[9].result.outcome == workbench::Outcome::refused &&
               entries[10].result.outcome == workbench::Outcome::refused,
           "the trace has every command with its source and result");
    Application app(options);
    expect(app.repeat(entries, options.stage).empty(), "repeated commands go as recorded");
    expect(view_of(app.workbench) == *view && app.workbench.selection() == selection && app.workbench.time() == time &&
               !app.workbench.playing() && app.workbench.prim_info() &&
               app.workbench.renderer()->settings() == settings,
           "repeated commands lead to the same state");
    const auto repeated = still_image(app);
    expect(repeated.extent.width == image->extent.width && repeated.pixels == image->pixels,
           "repeated commands lead to the same image");
    expect_no_errors(app, "while commands are repeated");
}

void smoke(Options options) {
    options.camera = pxr::SdfPath("/Camera");
    std::uint64_t frames = 0;
    {
        Application app(options);
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(app.device.physical_device, &properties);
        std::cout << "Device: " << properties.deviceName << ", from HgiVulkan\nRenderer: " << options.renderer << '\n';
        expect_no_errors(app, "during startup");
        expect_validation(app);
        expect(app.workbench.display().heads_up.shown, "the heads-up display is shown at first");
        require(app.workbench, without_heads_up);
        app.settle();

        app.window.poll(false);
        check_frame(app, initial_size);
        // Overlapping frames, with the object moving, and no readback.
        const bool merlin = options.renderer == "HdMerlinRendererPlugin";
        std::optional<RendererTransfers> transfers;
        if (merlin) transfers = merlin_transfers(app);
        const auto before = app.presenter.counters();
        for (int i = 0; i < 60; ++i) {
            app.workbench.advance(1.0 / 60);
            app.window.poll(false);
            expect(app.frame(), "an animated frame presents");
        }
        const auto after = app.presenter.counters();
        expect(after.frames == before.frames + 60 && after.capture_readbacks == before.capture_readbacks,
               "ordinary frames read nothing back");
        expect(after.glyph_uploads <= before.glyph_uploads + win32::Presenter::frames_in_flight,
               "unchanged text uploads no glyphs");
        if (merlin) check_merlin_copies(app, *transfers, 60);
        check_report(app, merlin);
        check_heads_up(app, merlin);
        check_observations(app, merlin);
        check_playing(app);
        check_timeline(app);
        check_menus(app);
        check_hydra_scene(app);
        check_viewer_mode(app);
        check_prims(app);
        check_properties(app);
        check_camera(app);
        check_stage_change(app);
        check_picking(app);
        check_picking_instances(app, options);
        check_display(app, options);
        expect_no_errors(app, "with other display settings");
        check_renderer(app, options);
        check_opening(app, options);
        check_switching(app);
        check_loading(app, options);
        check_variants(app, options);
        check_workflow(app, options);
        check_frame(app, initial_size);
        expect_no_errors(app, "in steady frames");
        // A still scene converges, so that an idle window can sleep.
        for (int i = 0; i < 30 && app.changed; ++i) app.frame();
        expect(!app.changed, "a still scene converges");

        for (const VkExtent2D size : {VkExtent2D{800, 600}, {801, 457}, {1500, 900}}) {
            resize(app, size);
            check_frame(app, size);
            for (int i = 0; i < 3; ++i) app.frame();
        }
        expect_no_errors(app, "while resizing");

        ShowWindow(app.window.handle(), SW_MINIMIZE);
        app.window.poll(false);
        expect(!app.frame(), "a minimized window presents nothing");
        ShowWindow(app.window.handle(), SW_RESTORE);
        app.window.poll(false);
        check_frame(app, {1500, 900});
        expect_no_errors(app, "after minimizing");
        if (merlin) check_merlin_transfers(app); // Resizing caused no fallback either.
        // Frames are still in flight when the application shuts down.
        app.frame();
        choose(app, "menus-file", "quit");
        expect(app.window.closed(), "a menu quits");
        frames = app.presenter.counters().frames;
    }
    check_free_camera(options);
    check_trace(options);
    std::cout << "Smoke test passed: " << frames << " frames, no unexpected validation errors\n";
}

// Files with Gaussian splats, which plugins read, are drawn by Merlin among meshes, and can be picked and
// read again. The stage is tests/fixtures/splats.usda, whose splats have a standard deviation of 0.1 and an opacity of
// 0.8.
void check_splats(Options options) {
    options.camera = pxr::SdfPath("/Camera");
    Application app(options);
    require(app.workbench, without_heads_up);
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    app.window.poll(false);
    expect_validation(app);
    using Linear = std::array<double, 3>;
    const Linear grey{background[0], background[1], background[2]}, wall{0.05, 0.4, 0.1};
    const Linear red{0.9, 0.2, 0.1}, blue{0.1, 0.2, 0.9};
    bool trained = true; // Merlin takes the colors of splats as sRGB, and decodes them after blending.
    // A splat over what lies behind it, at so many standard deviations from its center.
    const auto over = [&](const Linear& splat, const Linear& behind, double deviations, double opacity = 0.8) {
        const auto alpha = opacity * std::exp(-deviations * deviations / 2);
        const auto decoded = [&](double value) {
            if (!trained) return value;
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        Linear result;
        for (std::size_t i = 0; i < 3; ++i) result[i] = decoded(splat[i] * alpha) + behind[i] * (1 - alpha);
        return result;
    };
    const auto shows = [](const win32::Capture& image, double x, double y, const Linear& color, int tolerance) {
        const auto [width, height] = image.extent;
        const auto column = std::size_t(width / 2. + x * height / 2), row = std::size_t(height / 2. - y * height / 2);
        const auto* bytes = &image.pixels[(row * width + column) * 4];
        const Color actual{bytes[0], bytes[1], bytes[2]}, expected = encode_srgb(color[0], color[1], color[2]);
        if (close(actual, expected, tolerance)) return true;
        std::cerr << "At " << x << ", " << y << ":";
        for (std::size_t i = 0; i < 3; ++i) std::cerr << ' ' << int(actual[i]) << '/' << int(expected[i]);
        std::cerr << '\n';
        return false;
    };
    const auto shows_all = [&](const win32::Capture& image) {
        return shows(image, -0.5, 0, over(red, grey, 0), 3) && shows(image, -0.4, 0, over(red, grey, 1), 4) &&
               shows(image, -0.5, -0.1, over(red, grey, 1), 4) && shows(image, -0.5, 0.6, grey, 1) &&
               shows(image, 0.5, 0, over(blue, wall, 0), 3) && shows(image, 0.6, 0, over(blue, wall, 1), 4) &&
               shows(image, 0.5, -0.6, wall, 1);
    };
    const pxr::SdfPath splats("/Splats/Splat");
    const auto selects = [&](double x, double y, const pxr::SdfPathVector& paths) {
        const auto aspect = double(app.request.extent.width) / app.request.extent.height;
        click_scene(app, (1 + x / aspect) / 2, (1 - y) / 2);
        return app.workbench.selection() == paths;
    };

    expect(shows_all(still_image(app)), "splats are drawn over the background and a mesh, and hidden behind the mesh");
    check_merlin_transfers(app);
    expect(selects(0.5, -0.6, {pxr::SdfPath("/Wall")}), "a click selects the mesh before a splat");
    expect(selects(-0.5, 0, {splats}), "a click selects splats");
    // The scene index with which OpenUSD 26.08 marks what is selected does not know splats. Expect them mixed with yellow
    // here once it does.
    expect(shows_all(still_image(app)), "selected splats are not highlighted");
    expect(selects(-0.5, 0.6, {}), "a click beside the splats clears the selection");

    const auto turn = [&](const std::string& flag, bool on) {
        for (const auto& setting : app.workbench.renderer()->settings())
            if (setting.name == flag) require(app.workbench, workbench::SetRendererSettings{{{setting.key, on}}});
        expect(std::get<bool>(renderer_setting(app, flag).first) == on, "a setting for splats changes: " + flag);
    };
    const std::string on_gpu = "GPU Gaussian execution", srgb = "Gaussian sRGB radiance";
    expect(std::get<bool>(renderer_setting(app, srgb).first), "the colors of splats are taken as sRGB at first");
    const auto initial = std::get<bool>(renderer_setting(app, on_gpu).first);
    for (const bool gpu : {!initial, initial}) {
        turn(on_gpu, gpu);
        expect(shows_all(still_image(app)), "splats look the same when Merlin prepares them elsewhere");
        turn(srgb, trained = false);
        expect(shows_all(still_image(app)), "splats with linear colors are not decoded, and the mesh stays as it is");
        turn(srgb, trained = true);
    }
    expect_no_errors(app, "with splats");

    // Storm leaves them out without a word. What else the stage has is not compared, because of the known defect that
    // Storm sometimes shows nothing at all.
    require(app.workbench, workbench::UseRenderer{hydra::storm()});
    expect(shows(still_image(app), -0.5, 0, grey, 1) && selects(-0.5, 0, {}), "Storm does not draw splats");
    expect(app.message->read().empty(), "Storm does not tell that it leaves something out");
    expect_no_errors(app, "with splats and Storm");
    require(app.workbench, workbench::UseRenderer{options.renderer});

    // Each format opens as a stage of its own.
    const auto open = [&](const std::filesystem::path& path) {
        const auto name = path.u8string();
        app.requested.push_back(workbench::OpenStage{std::string(name.begin(), name.end())});
        app.execute_requested();
        app.settle();
    };
    for (const char* file : {"one-gaussian-ascii.ply", "compressed-sh1.ply", "decode-degree1-v2.spz", "decode-v4.spz",
                             "decode-degree1.sog", "decode-degree1-v3.sog", "decode-known.splat"}) {
        open(options.splats / file);
        const auto prim = app.workbench.stage()->GetPrimAtPath(pxr::SdfPath("/Asset/Splat"));
        expect(app.message->read().empty() && prim && prim.GetTypeName() == "ParticleField3DGaussianSplat",
               std::string("a splat file opens: ") + file + ' ' + app.message->read());
        const auto image = still_image(app);
        const auto empty = encode_srgb(grey[0], grey[1], grey[2]);
        std::size_t drawn = 0;
        for (std::size_t i = 0; i < image.pixels.size(); i += 4)
            drawn += !close(Color{image.pixels[i], image.pixels[i + 1], image.pixels[i + 2]}, empty, 5);
        std::cout << file << ": " << drawn << " pixels\n";
        expect(drawn > 0, std::string("a splat file is drawn: ") + file);
    }
    const auto stage = app.workbench.stage();
    open(options.splats / "mesh-not-gaussian.ply");
    expect(app.workbench.stage() == stage && app.message->read().find("GSPLY-E001") != std::string::npos,
           "a file without splats is refused with the plugin's reason");
    app.hgi.take_errors();

    // A file that changes on disk.
    const auto directory =
        std::filesystem::temp_directory_path() / (L"kumi-usd-splats-\u3042-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directory(directory);
    const auto path = directory / "one.splat";
    const auto write = [&](const Color& color) {
        const std::array<float, 6> place{0, 0, 0, 1, 1, 1}; // Position and scale.
        const std::array<std::uint8_t, 8> rest{color[0], color[1], color[2], 204, 255, 128, 128, 128}; // And rotation.
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(place.data()), sizeof place);
        file.write(reinterpret_cast<const char*>(rest.data()), sizeof rest);
    };
    write({230, 51, 26});
    open(path);
    expect(app.message->read().empty() && shows(still_image(app), 0, 0, over({230 / 255., 0.2, 26 / 255.}, grey, 0), 3),
           "a splat is in the middle of the first view of its file");
    write({26, 51, 230});
    // OpenUSD compares modification times in whole seconds on Windows.
    std::filesystem::last_write_time(path, std::filesystem::last_write_time(path) + std::chrono::seconds(2));
    app.requested.push_back(workbench::ReloadLayers{});
    app.execute_requested();
    expect(app.message->read().empty() && shows(still_image(app), 0, 0, over({26 / 255., 0.2, 230 / 255.}, grey, 0), 3),
           "a splat file is read again");
    std::filesystem::remove_all(directory);
    expect_no_errors(app, "after opening splat files");
    std::cout << "Smoke test passed\n";
}

// ---- Scene test --------------------------------------------------------------------------------------------------

// What a window shows after a step, as an agent would read it, and the image in the view.
struct SceneState {
    pxr::JsObject session, properties;
    win32::Capture image;
};

// One operation, as a person does it with mouse and keyboard, and as an agent asks for it.
struct SceneStep {
    std::string name;
    bool changes_view = false;
    std::function<void(Application&)> by_person;
    std::string command;
    std::function<pxr::JsObject()> arguments = [] { return pxr::JsObject{}; }; // Called when it is this step's turn.
};

// The share of pixels with a channel that differs by more than 2 of 255.
double different(const win32::Capture& one, const win32::Capture& other) {
    expect(one.extent.width == other.extent.width && one.extent.height == other.extent.height,
           "both views have the same size");
    std::size_t count = 0;
    for (std::size_t i = 0; i < one.pixels.size(); i += 4) {
        bool same = true;
        for (std::size_t channel = 0; channel < 3; ++channel)
            same &= std::abs(int(one.pixels[i + channel]) - int(other.pixels[i + channel])) <= 2;
        count += !same;
    }
    return double(count) / std::max<std::size_t>(1, one.pixels.size() / 4);
}

// A person and an agent do the same on a published scene, each in a window of their own, and after every step both
// windows must have the same state and the same image. tests/scenes/run.py starts this.
void scene_test(Options options) {
    using pxr::JsArray, pxr::JsObject, pxr::JsValue;
    const auto subject = options.subject;
    const auto path = JsValue(subject.GetString());
    const auto name = subject.GetName();
    const auto text = [](const JsValue& value) { return automation::write_line(value); };
    // A transport may write 1.0 as 1, so numbers are compared by their value.
    const std::function<JsValue(const JsValue&)> plain = [&](const JsValue& value) {
        if (value.IsInt() || value.IsUInt64()) return JsValue(value.GetReal());
        if (value.IsArray()) {
            JsArray result;
            for (const auto& each : value.GetJsArray()) result.push_back(plain(each));
            return JsValue(result);
        }
        if (!value.IsObject()) return value;
        JsObject result;
        for (const auto& [key, each] : value.GetJsObject()) result[key] = plain(each);
        return JsValue(result);
    };
    // Without the frames, which each window counts for itself.
    const auto comparable = [&](const JsObject& reply) {
        auto result = plain(automation::read_line(text(reply))).GetJsObject();
        result.erase("frame");
        return result;
    };
    const auto directory = options.scene_test;
    std::filesystem::create_directories(directory);
    expect(std::filesystem::is_empty(directory), "the output directory is empty");

    float scale = 1; // Of the window: physical pixels for each logical one.
    const auto window_of = [&](const char* who) {
        options.trace = directory / (std::string(who) + ".jsonl");
        // Also for the person, since the row about agents takes some of the view's height.
        options.agents = "test-" + std::to_string(GetCurrentProcessId());
        auto app = std::make_unique<Application>(options);
        app->choose_stage = [&] { return path_of(options.stage); };
        app->window.poll(false);
        expect(app->connection && app->frame(), "the window lets agents connect");
        scale = app->window.scale();
        if (pxr::TfGetenvBool("HGIVULKAN_DEBUG", false)) expect_validation(*app);
        return app;
    };
    const auto shows = [](Application& app) {
        app.dispatch_input();
        app.settle();
        expect(app.frame(), "a step presents");
    };
    // Scrolls as a person would to reach a row.
    const auto click_row = [&](Application& app, const std::string& list, const std::string& key) {
        take(app.runtime->update([&](authoring::Change& change) { change.reveal_item(list, key); }));
        shows(app);
        click(app, list + "-item-" + key);
    };
    const auto drag = [](Application& app, LONG right, LONG down) {
        const auto [x, y] = center(app, "viewport");
        const auto alt = [](BYTE state) {
            std::array<BYTE, 256> keys{};
            keys[VK_MENU] = state;
            SetKeyboardState(keys.data());
        };
        alt(0x80);
        SendMessageW(app.window.handle(), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
        SendMessageW(app.window.handle(), WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x + right, y + down));
        SendMessageW(app.window.handle(), WM_LBUTTONUP, 0, MAKELPARAM(x + right, y + down));
        alt(0);
    };

    // What the agent found out by reading, for its later steps.
    std::string property;
    pxr::SdfPath picked; // By the person: an agent cannot pick, but can select what a person points at.
    const auto of_subject = [&](bool loaded) {
        return JsObject{{"paths", JsArray{path}}, {"loaded", JsValue(loaded)}};
    };
    const std::vector<SceneStep> steps{
        {"open", false, [](Application& app) { choose(app, "menus-file", "open"); }, "stage.open",
         [&] { return JsObject{{"path", JsValue(options.stage)}}; }},
        {"search", false,
         [&](Application& app) {
             click(app, "prim-search");
             for (const char unit : name) SendMessageW(app.window.handle(), WM_CHAR, WPARAM(unit), 1);
         },
         "prims.search", [&] { return JsObject{{"text", JsValue(name)}}; }},
        {"select", false, [&](Application& app) { click_row(app, "prims", subject.GetString()); }, "selection.set",
         [&] { return JsObject{{"paths", JsArray{path}}}; }},
        {"frame", true, [](Application& app) { choose(app, "view-menus-camera", "frame"); }, "camera.frame"},
        {"end search", false,
         [](Application& app) {
             click(app, "prim-search");
             press(app, VK_ESCAPE, {});
         },
         "prims.search"},
        {"orbit", true, [&](Application& app) { drag(app, 80, 40); }, "camera.orbit",
         [&] {
             const auto degrees = [&](int pixels) { return JsValue(double(pixels / scale) / 4); }; // As a drag does.
             return JsObject{{"left", degrees(80)}, {"up", degrees(40)}};
         }},
        {"zoom", true,
         [](Application& app) {
             auto at = center(app, "viewport");
             ClientToScreen(app.window.handle(), &at);
             SendMessageW(app.window.handle(), WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(at.x, at.y));
         },
         "camera.zoom", [] { return JsObject{{"factor", JsValue(0.88)}}; }},
        {"variant", true,
         [&](Application& app) {
             const auto box = "variant-" + subject.GetString() + "-" + options.variant_set;
             click(app, box);
             shows(app);
             click(app, box + "-option-" + options.variant);
         },
         "variant.set",
         [&] {
             return JsObject{
                 {"prim", path}, {"variant_set", JsValue(options.variant_set)}, {"variant", JsValue(options.variant)}};
         }},
        {"unload", true, [](Application& app) { choose(app, "menus-edit", "unload"); }, "prims.load",
         [&] { return of_subject(false); }},
        {"load", true, [](Application& app) { choose(app, "menus-edit", "load"); }, "prims.load",
         [&] { return of_subject(true); }},
        // Not before the variant, which the inspector offers only while no property is selected.
        {"inspect", false,
         [&](Application& app) { click_row(app, "properties", app.workbench.property_rows()->rows.front().name); },
         "property.select", [&] { return JsObject{{"name", JsValue(property)}}; }},
        {"pick", false, [](Application& app) { click_scene(app, 0.5, 0.5); }, "selection.set",
         [&] { return JsObject{{"paths", JsArray{JsValue(picked.GetString())}}}; }},
        {"deselect", true, [](Application& app) { click_scene(app, 0.5, 0.5, MK_CONTROL); }, "selection.set"},
        {"reload", false, [](Application& app) { choose(app, "menus-file", "reload"); }, "stage.reload"},
        {"reset", true, [](Application& app) { choose(app, "view-menus-camera", "reset"); }, "camera.reset"},
        {"background", true, [](Application& app) { choose(app, "view-menus-display", "background", "white"); },
         "view.background", [] { return JsObject{{"background", JsValue("white")}}; }},
        // No control offers this one, so the person's goes in where those of the controls do.
        {"missing variant", false,
         [&](Application& app) {
             app.requested.push_back(workbench::SetVariant{subject, options.variant_set, "no such variant"});
             app.execute_requested();
         },
         "variant.set",
         [&] {
             return JsObject{{"prim", path},
                             {"variant_set", JsValue(options.variant_set)},
                             {"variant", JsValue("no such variant")}};
         }},
    };
    // Read once at the end, where both windows have the same stage.
    const std::vector<std::pair<std::string, JsObject>> observations{
        {"stage", {}},
        {"properties", {{"path", path}}},
        {"metadata", {{"path", path}}},
        {"layers", {{"path", path}}},
        {"composition", {{"path", path}}},
    };
    // All prims, page by page.
    const auto all_prims = [&](const std::function<JsObject(const JsObject&)>& read) {
        std::vector<std::string> paths;
        JsObject query{{"count", JsValue(1000)}};
        while (true) {
            const auto page = read(query);
            expect(page.contains("rows"), "a page of prims can be read");
            for (const auto& row : page.at("rows").GetJsArray())
                paths.push_back(row.GetJsObject().at("asset").GetJsObject().at("path").GetString());
            const auto& asset = page.at("asset").GetJsObject();
            if (!asset.contains("next")) return paths;
            query = asset.at("next").GetJsObject();
        }
    };

    std::vector<SceneState> states;
    std::vector<JsObject> observed;
    std::vector<std::string> prims;
    {
        const auto window = window_of("person");
        auto& app = *window;
        const auto read = [&](const std::string& operation, const JsObject& arguments) {
            const auto own = app.workbench.permissions();
            app.workbench.grant({.read = true});
            const auto reply = app.agent.call("observe." + operation, arguments);
            app.workbench.grant(own);
            expect(reply.contains("result"), "the person's window can be read: " + text(reply));
            return reply.at("result").GetJsObject();
        };
        for (const auto& step : steps) {
            step.by_person(app);
            shows(app);
            auto image = still_image(app);
            if (step.name == "open") {
                // The known defect with Storm must not look like a scene.
                win32::Capture empty = image;
                for (std::size_t i = 0; i < empty.pixels.size(); ++i) empty.pixels[i] = image.pixels[i % 4];
                expect(different(image, empty) > 0.01, "the view shows the scene, not only its background");
            }
            if (step.name == "pick") {
                expect(app.workbench.selection().size() == 1 && app.workbench.selection()[0].HasPrefix(subject),
                       "a click in the middle selects what was framed");
                picked = app.workbench.selection()[0];
            }
            if (step.changes_view)
                expect(different(image, states.back().image) > 0.01, step.name + " changes the view");
            win32::save_image(image,
                              directory / ("person-" + std::to_string(states.size()) + "-" + step.name + ".png"));
            states.push_back(
                {comparable(read("session", {})), comparable(read("properties", {{"path", path}})), std::move(image)});
        }
        for (const auto& [operation, arguments] : observations)
            observed.push_back(comparable(read(operation, arguments)));
        prims = all_prims([&](const JsObject& query) { return read("prims", query); });
        expect_no_errors(app, "while a person works with the scene");
    }

    struct Reply {
        std::string tool;
        double ms;
        std::size_t bytes;
    };
    std::vector<Reply> replies;
    std::vector<double> differences;
    {
        const auto window = window_of("agent");
        auto& app = *window;
        AgentClient client(app);
        const auto call = [&](const std::string& tool, const JsObject& arguments = {}) {
            const auto start = std::chrono::steady_clock::now();
            const auto reply = client(tool, arguments);
            const auto took = std::chrono::steady_clock::now() - start;
            replies.push_back({tool, std::chrono::duration<double, std::milli>(took).count(), text(reply).size()});
            return reply;
        };
        const auto request = [&](const SceneStep& step) {
            return JsObject{{"command", JsValue(step.command)}, {"arguments", step.arguments()}};
        };
        const auto session = [&] { return comparable(call("observe_session")); };

        // Without permission nothing happens, whatever the kind of command.
        const auto before = view_of(app.workbench);
        const auto stage = app.workbench.stage();
        for (const auto& step : steps) {
            expect(told(call("command_run", request(step)), "outcome") == "refused",
                   step.name + " is refused without permission");
        }
        expect(told(call("observe_session"), "reason") == "not_permitted" && app.workbench.stage() == stage &&
                   app.workbench.selection().empty() && view_of(app.workbench) == before,
               "an agent without permission reads and changes nothing");
        for (const char* id : {"agent-reads", "agent-view-state-option-allow", "agent-edit-option-ask",
                               "agent-external-access-option-ask"}) {
            click(app, id);
            shows(app);
        }

        const auto decide = [&](const char* button) {
            std::this_thread::sleep_for(ui::AgentPanel::reading_time);
            shows(app);
            click(app, button);
            shows(app);
        };
        bool declined = false;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const auto& step = steps[i];
            const auto& expected = states[i];
            if (step.name == "select") {
                const auto found = call("observe_prims", {{"name", JsValue(name)}});
                expect(std::ranges::any_of(found.at("rows").GetJsArray(),
                                           [&](const JsValue& row) {
                                               return row.GetJsObject().at("asset").GetJsObject().at("path") == path;
                                           }),
                       "an agent finds the prim by its name");
            }
            if (step.name == "inspect") {
                const auto found = call("observe_properties", {{"path", path}});
                property = found.at("rows")
                               .GetJsArray()
                               .front()
                               .GetJsObject()
                               .at("asset")
                               .GetJsObject()
                               .at("name")
                               .GetString();
            }
            auto reply = call("command_run", request(step));
            if (told(reply, "outcome") == "waiting") {
                expect(session() == comparable(call("observe_session")), "a request that waits changes nothing");
                if (step.name == "unload" && !std::exchange(declined, true)) {
                    const auto revision = app.workbench.revision();
                    decide("agent-refuse");
                    reply = call("command_result", {{"request", reply.at("request")}});
                    expect(told(reply, "outcome") == "refused" && app.workbench.revision() == revision,
                           "what a person refuses does not run");
                    reply = call("command_run", request(step));
                }
                decide("agent-approve");
                reply = call("command_result", {{"request", reply.at("request")}});
            }
            expect(told(reply, "outcome") == (step.name == "missing variant" ? "refused" : "succeeded"),
                   step.name + " by an agent: " + text(reply));
            shows(app);
            const auto image = still_image(app);
            win32::save_image(image, directory / ("agent-" + std::to_string(i) + "-" + step.name + ".png"));
            const auto now = session();
            expect(now == expected.session, step.name + " leads to the same session.\nPerson: " +
                                                text(expected.session) + "\nAgent: " + text(now));
            expect(comparable(call("observe_properties", {{"path", path}})) == expected.properties,
                   step.name + " leads to the same properties");
            differences.push_back(different(image, expected.image));
            // Where two surfaces nearly coincide, a few pixels can show the other one.
            expect(differences.back() < 0.001, step.name + " leads to the same image, but " +
                                                   std::to_string(100 * differences.back()) + "% differ");
        }

        const auto readbacks = app.presenter.counters().capture_readbacks;
        for (std::size_t i = 0; i < observations.size(); ++i) {
            const auto& [operation, arguments] = observations[i];
            expect(comparable(call("observe_" + operation, arguments)) == observed[i],
                   "an agent reads the same " + operation);
        }
        expect(all_prims([&](const JsObject& query) { return call("observe_prims", query); }) == prims,
               "an agent reads the same prims");
        for (const char* tool : {"observe_presentation", "observe_diagnostics", "observe_hydra_scenes", "command_list"})
            expect(!call(tool).contains("reason"), std::string(tool) + " answers");
        expect(app.presenter.counters().capture_readbacks == readbacks, "observing reads nothing back");
        expect_no_errors(app, "while an agent works with the scene");
    }

    // Both gave the same commands, and the workbench judged them in the same way.
    struct Given {
        std::string command, arguments;
        workbench::Outcome outcome;
        std::vector<std::string> messages;
        bool operator==(const Given&) const = default;
    };
    const auto given = [&](const char* who, Source source) {
        std::vector<Given> result;
        std::size_t forbidden = 0, declined = 0;
        for (const auto& entry : automation::read_trace(directory / (std::string(who) + ".jsonl"))) {
            if (entry.request.source == Source::command_line) continue;
            expect(entry.request.source == source, "the trace names who gave a command");
            if (source == Source::agent && entry.permission == workbench::Permission::refuse) {
                ++forbidden;
                continue;
            }
            if (entry.permission == workbench::Permission::ask && !entry.request.approved) {
                ++declined;
                continue;
            }
            Given now{std::string(workbench::id(entry.request.command)),
                      text(automation::write_arguments(entry.request.command)),
                      entry.result.outcome,
                      {}};
            for (const auto& diagnostic : entry.result.diagnostics) now.messages.push_back(diagnostic.message);
            // A person's search follows each letter.
            if (now.command == "prims.search" && !result.empty() && result.back().command == now.command)
                result.back() = std::move(now);
            else
                result.push_back(std::move(now));
        }
        return std::tuple(result, forbidden, declined);
    };
    const auto [by_person, none, never] = given("person", Source::person);
    const auto [by_agent, forbidden, declined] = given("agent", Source::agent);
    expect(none == 0 && never == 0 && forbidden == steps.size() && declined == 1,
           "the trace has what an agent asked for in vain");
    expect(by_person.size() == steps.size() && by_person.size() == by_agent.size(), "each step is one command");
    for (std::size_t i = 0; i < steps.size(); ++i)
        expect(by_person[i] == by_agent[i], steps[i].name + " is the same command. Person: " + by_person[i].command +
                                                " " + by_person[i].arguments + ", agent: " + by_agent[i].command + " " +
                                                by_agent[i].arguments);

    std::ofstream file(directory / "replies.json");
    file << "{\n\"prims\": " << prims.size() << ",\n\"image_difference_percent\": [";
    for (std::size_t i = 0; i < differences.size(); ++i) file << (i ? ", " : "") << 100 * differences[i];
    file << "],\n\"replies\": [";
    for (std::size_t i = 0; i < replies.size(); ++i)
        file << (i ? ",\n" : "\n") << R"({"tool": ")" << replies[i].tool << R"(", "ms": )" << replies[i].ms
             << ", \"bytes\": " << replies[i].bytes << "}";
    file << "\n]\n}\n";
    if (!file) throw std::runtime_error("Cannot write the results");
    std::cout << "Scene test passed: " << steps.size() << " steps by a person and by an agent, " << prims.size()
              << " prims\n";
}

// ---- Benchmark ---------------------------------------------------------------------------------------------------

// Gives the viewport the requested size in pixels.
void fit_viewport(Application& app, const Options& options) {
    // The bars and the lower panes take the rest, so find the window's size from the viewport's.
    VkExtent2D window{std::uint32_t(options.viewport_width), std::uint32_t(options.viewport_height)};
    const auto matches = [&] {
        return int(app.request.extent.width) == options.viewport_width &&
               int(app.request.extent.height) == options.viewport_height;
    };
    for (int i = 0; i < 4 && !matches(); ++i) {
        resize(app, window);
        if (!app.frame()) throw std::runtime_error("The window is not visible");
        const auto higher = options.viewport_height - int(app.request.extent.height);
        window.width += options.viewport_width - int(app.request.extent.width);
        window.height += higher;
        const auto top = app.top_height->read() + higher / app.window.scale();
        take(app.runtime->update([&](authoring::Change& change) { change.set(*app.top_height, top); }));
    }
    if (!matches()) throw std::runtime_error("The viewport cannot get the requested size on this desktop");
}

// Draws the stage's integer time codes in turn, as benchmarks/usdview_comparison/usdview_benchmark.py does in usdview.
void benchmark(const Options& options) {
    constexpr int warmup = 60;
    Application app(options);
    require(app.workbench, without_heads_up); // As in usdview. The last image shows the scene alone.
    fit_viewport(app, options);

    std::ofstream file(options.benchmark);
    file << std::setprecision(6);
    const auto write = [&](const char* name, const std::vector<double>& samples) {
        file << ",\n\"" << name << "\": [";
        for (std::size_t i = 0; i < samples.size(); ++i) file << (i ? "," : "") << samples[i];
        file << "]";
    };
    std::vector<double> interval, hydra, fence, swapchain, idle, span, copy, ui;
    const auto start = app.workbench.stage()->GetStartTimeCode();
    const int codes = std::max(1, int(app.workbench.stage()->GetEndTimeCode() - start));
    std::optional<RendererTransfers> before;
    auto last = std::chrono::steady_clock::now();
    for (int i = 0; i < warmup + options.frames; ++i) {
        if (i == warmup) before = RendererTransfers::read(app.viewport.statistics());
        require(app.workbench, workbench::SetTime{start + i % codes});
        app.window.poll(false);
        if (!app.frame()) throw std::runtime_error("The window is not visible");
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
        if (i < warmup) continue;
        interval.push_back(elapsed);
        hydra.push_back(app.viewport.cpu_render());
        if (const auto& timings = app.presenter.completed()) {
            fence.push_back(timings->cpu_fence_wait);
            swapchain.push_back(timings->cpu_swapchain_wait);
            idle.push_back(timings->cpu_idle_wait);
            if (timings->gpu_producer) span.push_back(*timings->gpu_producer);
            if (timings->gpu_copy) copy.push_back(*timings->gpu_copy);
            if (timings->gpu_ui) ui.push_back(*timings->gpu_ui);
        }
    }
    const auto after = RendererTransfers::read(app.viewport.statistics());
    file << "{\n\"host\": \"KumiUSD\",\n\"viewport\": [" << app.request.extent.width << "," << app.request.extent.height
         << "],\n\"vsync\": " << (options.vsync ? "true" : "false") << ",\n\"warmup\": " << warmup;
    if (before && after)
        file << ",\n\"mode\": \"" << after->mode << "\",\n\"gpu_copies\": " << after->copies - before->copies
             << ",\n\"gpu_copy_bytes\": " << after->copied_bytes - before->copied_bytes
             << ",\n\"cpu_uploads\": " << after->cpu[0] - before->cpu[0]
             << ",\n\"cpu_downloads\": " << after->cpu[1] - before->cpu[1]
             << ",\n\"cpu_readbacks\": " << after->cpu[2] - before->cpu[2];
    write("frame_ms", interval);
    write("render_call_ms", hydra);
    write("cpu_fence_wait_ms", fence);
    write("cpu_swapchain_wait_ms", swapchain);
    write("cpu_idle_wait_ms", idle);
    write("gpu_scene_span_ms", span);
    write("gpu_copy_ms", copy);
    write("gpu_ui_ms", ui);
    file << "\n}\n";

    // The image at the first time code, for a comparison with the other host's.
    require(app.workbench, workbench::SetTime{start});
    for (int i = 0; i < 30; ++i) app.frame();
    win32::Capture capture;
    app.frame(&capture);
    auto image = options.benchmark;
    std::ofstream pixels(image.replace_extension(".ppm"), std::ios::binary);
    pixels << "P6\n" << options.viewport_width << " " << options.viewport_height << "\n255\n";
    const auto left = std::size_t(std::lround(app.request.content.origin.x * app.window.scale()));
    const auto top = std::size_t(std::lround(app.request.content.origin.y * app.window.scale()));
    for (int y = 0; y < options.viewport_height; ++y)
        for (int x = 0; x < options.viewport_width; ++x)
            pixels.write(
                reinterpret_cast<const char*>(&capture.pixels[((top + y) * capture.extent.width + left + x) * 4]), 3);
    app.report_errors();
    if (!file || !pixels) throw std::runtime_error("Cannot write the benchmark's results");
}

// Operates the panels on a stage from benchmarks/interaction/make_scene.py, by input to the window. Each sample is the
// time from the input until its commands are executed and the panels have their new state, and then until the frame that
// shows it is submitted.
void interaction_benchmark(const Options& options) {
    Application app(options);
    const auto window = app.window.handle();
    require(app.workbench, workbench::SetPlaying{false});
    app.settle();
    app.window.poll(false);

    std::ofstream file(options.interaction_benchmark);
    file << std::setprecision(6) << "{";
    const char* separator = "\n";
    const auto correct = [](bool condition, const std::string& step) {
        if (!condition) throw std::runtime_error("The step \"" + step + "\" did not do what it measures");
    };
    // `act` gives input to the window. `prepare` is not measured, and nor are the first samples.
    using Step = std::function<void()>;
    const auto measure = [&](const std::string& name, int count, const Step& prepare, const Step& act,
                             const std::function<bool()>& done) {
        constexpr int warmup = 2;
        std::array<std::vector<double>, 2> samples;
        for (int i = 0; i < warmup + count; ++i) {
            prepare();
            app.dispatch_input();
            app.settle();
            for (std::uint32_t j = 0; j <= win32::Presenter::frames_in_flight; ++j) app.frame();
            const auto start = std::chrono::steady_clock::now();
            act();
            app.dispatch_input();
            app.settle();
            const auto settled = std::chrono::steady_clock::now();
            const bool presented = app.frame();
            const auto end = std::chrono::steady_clock::now();
            correct(presented && done(), name);
            if (i < warmup) continue;
            samples[0].push_back(std::chrono::duration<double, std::milli>(settled - start).count());
            samples[1].push_back(std::chrono::duration<double, std::milli>(end - settled).count());
        }
        file << std::exchange(separator, ",\n") << "\"" << name << "\": {";
        for (std::size_t part = 0; part < samples.size(); ++part) {
            file << (part ? ", \"frame_ms\": [" : "\"update_ms\": [");
            for (std::size_t i = 0; i < samples[part].size(); ++i) file << (i ? "," : "") << samples[part][i];
            file << "]";
        }
        file << "}";
    };
    const auto press_at = [&](POINT at) {
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(at.x, at.y));
        SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(at.x, at.y));
    };
    const auto key = [&](WPARAM code) { SendMessageW(window, WM_KEYDOWN, code, 1); };
    const auto type = [&](const wchar_t* text) {
        for (; *text; ++text) SendMessageW(window, WM_CHAR, *text, 1);
    };
    const auto wheel = [&](POINT at, int notches) {
        ClientToScreen(window, &at);
        SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, notches * WHEEL_DELTA), MAKELPARAM(at.x, at.y));
    };
    const auto offset = [&](const char* id) { return app.runtime->scroll(id)->geometry.offset.y; };
    const auto rows = [&] { return app.workbench.prim_rows()->rows.size(); };
    const auto selects = [&](const char* path) {
        return app.workbench.selection() == pxr::SdfPathVector{pxr::SdfPath(path)};
    };
    const Step nothing = [] {};
    const auto count = options.frames;

    measure(
        "open", std::min(count, 3), nothing,
        [&] {
            app.requested.push_back(workbench::OpenStage{options.stage});
            app.execute_requested();
        },
        [&] { return rows() == 3 && app.message->read().empty(); });

    app.frame();
    const auto toggle = center(app, "prims-toggle-/Many"), many = center(app, "prims-item-/Many"),
               detailed = center(app, "prims-item-/Detailed"), tree = center(app, "prims"),
               search = center(app, "prim-search"), table = center(app, "properties");
    const auto expand = [&](bool expanded) {
        return [&, expanded] {
            if ((rows() > 3) != expanded) press_at(toggle);
        };
    };
    const auto selecting = [&](POINT at) { return [&, at] { press_at(at); }; };
    measure("frame, collapsed", count, nothing, nothing, [&] { return rows() == 3; });
    measure("expand", count, expand(false), expand(true), [&] { return rows() > 3; });
    const auto all = rows();
    measure("collapse", count, expand(true), expand(false), [&] { return rows() == 3; });
    expand(true)();
    app.dispatch_input();
    app.settle();
    app.frame();
    measure("frame, expanded", count, nothing, nothing, [&] { return rows() == all; });
    const auto first = center(app, "prims-item-/Many/Prim000000"), second = center(app, "prims-item-/Many/Prim000001");
    measure("select", count, selecting(first), selecting(second), [&] { return selects("/Many/Prim000001"); });
    measure(
        "scroll the tree", count, [&] { wheel(tree, 1000000); }, [&] { wheel(tree, -1); },
        [&] { return offset("prims") > 0; });
    measure(
        "scroll the tree to its end", count, [&] { wheel(tree, 1000000); }, [&] { wheel(tree, -1000000); },
        [&] { return offset("prims") > 0; });
    wheel(tree, 1000000);
    // A change on the stage that leaves the tree as it was, but reads its rows again.
    const auto stage = app.workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    const auto value = stage->GetPrimAtPath(pxr::SdfPath("/Detailed")).GetAttribute(pxr::TfToken("value000000"));
    double next = 0;
    auto revision = app.workbench.revision();
    measure(
        "change the stage", count, [&] { revision = app.workbench.revision(); }, [&] { value.Set(++next); },
        [&] { return app.workbench.revision() == revision + 1 && rows() == all; });
    // One that changes a row, and that the stage's bounds depend on.
    const auto third = stage->GetPrimAtPath(pxr::SdfPath("/Many/Prim000002"));
    measure(
        "deactivate a prim", count,
        [&] {
            third.SetActive(true);
            app.settle();
            revision = app.workbench.revision();
        },
        [&] { third.SetActive(false); }, [&] { return app.workbench.revision() == revision + 1 && rows() == all; });
    third.SetActive(true);
    const Step end_search = [&] {
        press_at(search);
        key(VK_ESCAPE);
    };
    measure(
        "search without a match", count, end_search, [&] { type(L"q"); },
        [&] { return app.workbench.prim_rows()->matches == 0; });
    measure(
        "search with many matches", count, end_search, [&] { type(L"p"); },
        [&] { return app.workbench.prim_rows()->matches == std::min(all - 3, workbench::PrimRows::match_limit); });
    measure(
        "end the search", count,
        [&] {
            if (app.workbench.prim_rows()->search.empty()) type(L"q");
        },
        [&] { key(VK_ESCAPE); }, [&] { return rows() == all; });
    wheel(tree, 1000000); // The end of a search reveals the selected prim.
    app.dispatch_input();
    app.frame();
    expand(false)();
    app.dispatch_input();
    app.settle();
    app.frame();

    const auto properties = [&] { return app.workbench.property_rows()->rows.size(); };
    measure("show properties", count, selecting(many), selecting(detailed), [&] { return selects("/Detailed"); });
    const auto listed = properties();
    measure(
        "scroll the properties", count, [&] { wheel(table, 1000000); }, [&] { wheel(table, -1); },
        [&] { return offset("properties") > 0; });
    double time = 0;
    measure(
        "change the time", count, [&] { wheel(table, 1000000); },
        [&] { require(app.workbench, workbench::SetTime{time = time < 48 ? time + 1 : 0}); },
        [&] {
            return take(app.runtime->semantic(authoring::table_cell_id("properties", "animated", "value"))).value ==
                   std::to_string(int(time));
        });
    file << ",\n\"prims\": " << all - 1 << ", \"properties\": " << listed << "\n}\n";
    app.report_errors();
    if (!file) throw std::runtime_error("Cannot write the benchmark's results");
}

// Picks all over a still image, each time after a frame that the GPU may still draw, and then draws the image with and
// without a highlight.
void pick_benchmark(const Options& options) {
    constexpr int warmup = 8, columns = 10, rows = 5;
    Application app(options);
    fit_viewport(app, options);
    require(app.workbench, workbench::SetPlaying{false});
    require(app.workbench, workbench::ShowBoundingBoxes{{.shown = false}}); // Only the highlight is measured.
    app.settle();
    const auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
    const auto now = [] { return std::chrono::steady_clock::now(); };
    const auto draw = [&] {
        app.window.poll(false);
        if (!app.frame()) throw std::runtime_error("The window is not visible");
    };

    std::vector<double> picks, plain, highlighted;
    std::map<std::string, int> hits; // By the prim and the outermost instance.
    std::optional<workbench::Hit> hit;
    for (int i = 0; i < warmup + options.frames; ++i) {
        draw();
        const int cell = i * 37 % (columns * rows); // All of them in turn, and far from the last.
        const auto start = now();
        const auto found = app.pick((cell % columns + 0.5) / columns, (cell / columns + 0.5) / rows);
        const auto end = now();
        if (found) hit = found;
        if (i < warmup) continue;
        picks.push_back(ms(start, end));
        std::string name = "nothing";
        if (found) {
            name = found->prim.GetString();
            if (!found->instancers.empty()) name += " " + std::to_string(found->instancers.front().second);
        }
        ++hits[name];
    }
    if (!hit) throw std::runtime_error("The benchmark hit nothing");
    const auto frames = [&](std::vector<double>& samples) {
        app.settle();
        for (int i = 0; i < warmup; ++i) draw();
        auto last = now();
        for (int i = 0; i < options.frames; ++i) {
            draw();
            const auto end = now();
            samples.push_back(ms(last, end));
            last = end;
        }
    };
    frames(plain);
    require(app.workbench, workbench::SelectPrims{{hit->prim}});
    frames(highlighted);
    if (app.highlighted.empty()) throw std::runtime_error("The benchmark highlighted nothing");

    std::ofstream file(options.pick_benchmark);
    file << std::setprecision(6) << "{\n\"viewport\": [" << app.request.extent.width << "," << app.request.extent.height
         << "],\n\"hits\": {";
    const char* separator = "";
    for (const auto& [name, count] : hits)
        file << std::exchange(separator, ", ") << "\"" << name << "\": " << count; // Of the benchmark's own scenes.
    file << "}";
    const auto write = [&](const char* name, const std::vector<double>& samples) {
        file << ",\n\"" << name << "\": [";
        for (std::size_t i = 0; i < samples.size(); ++i) file << (i ? "," : "") << samples[i];
        file << "]";
    };
    write("pick_ms", picks);
    write("frame_ms", plain);
    write("highlighted_frame_ms", highlighted);
    file << "\n}\n";
    app.report_errors();
    if (!file) throw std::runtime_error("Cannot write the benchmark's results");
}

// Asks for the stage if the arguments name none. Then the result has none if the user cancelled.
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

// OpenUSD reads HGI_ENABLE_VULKAN while its libraries load, before any code here runs. If nobody set it, this starts the
// program again with it, so that whatever starts KumiUSD need not know of it, and gives back the exit code.
std::optional<int> restart_with_vulkan() {
    constexpr auto name = L"HGI_ENABLE_VULKAN";
    if (GetEnvironmentVariableW(name, nullptr, 0) != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND) return {};
    const auto check = [](bool done) {
        if (!done) throw std::runtime_error("Cannot restart KumiUSD with HGI_ENABLE_VULKAN=1");
    };
    check(SetEnvironmentVariableW(name, L"1"));
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
    std::wstring command_line = GetCommandLineW();
    // The job ends the second process if the first one is ended.
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    check(job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)));
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    check(CreateProcessW(path.c_str(), command_line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr,
                         &startup, &process));
    if (!AssignProcessToJobObject(job, process.hProcess)) {
        TerminateProcess(process.hProcess, 1);
        check(false);
    }
    ResumeThread(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    return int(code);
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--version") {
        std::cout << "KumiUSD " KUMIUSD_VERSION << std::endl;
        return 0;
    }
    try {
        DWORD processes[2];
        const bool own_console = GetConsoleProcessList(processes, 2) == 1; // Nothing else shows what went wrong.
        if (const auto code = restart_with_vulkan()) {
            if (*code != 0 && own_console) {
                std::cerr << "\nPress Enter to close this window." << std::endl;
                std::cin.get();
            }
            return *code;
        }
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        std::vector<std::string> arguments;
        for (int i = 1; i < argc; ++i) arguments.push_back(utf8(argv[i]));
        const auto options = parse(arguments);
        if (options.stage.empty()) return 0;
        if (options.smoke && options.renderer == "KumiTestRendererPlugin")
            check_background_renderer(options);
        else if (options.smoke && !options.splats.empty())
            check_splats(options);
        else if (options.smoke)
            smoke(options);
        else if (!options.scene_test.empty())
            scene_test(options);
        else if (!options.benchmark.empty())
            benchmark(options);
        else if (!options.interaction_benchmark.empty())
            interaction_benchmark(options);
        else if (!options.pick_benchmark.empty())
            pick_benchmark(options);
        else if (!options.repeat.empty()) {
            auto entries = automation::read_trace(options.repeat);
            // As for the stage, what the command line names takes the place of the first one.
            if (options.renderer_given)
                for (auto& entry : entries)
                    if (auto* use = std::get_if<workbench::UseRenderer>(&entry.request.command)) {
                        use->renderer = options.renderer;
                        break;
                    }
            Application app(options);
            const auto differences = app.repeat(entries, options.stage);
            std::cout << "Repeated " << entries.size() << " commands, with " << differences.size()
                      << " differences from the recorded ones" << std::endl;
            app.run();
        } else
            Application(options).run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
