#include "../application.hpp"
#include "../files.hpp"
#include <ui/dispatch.hpp>
#pragma warning(push, 0)
#include <pxr/imaging/hgi/hgi.h>
#include <pxr/usd/sdf/layer.h>
#pragma warning(pop)
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kumiusd {

namespace authoring = kumihimo::authoring;
using ui::take;

namespace {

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

// Reads a view and what it imports, by their paths within the directory of the views.
authoring::LoadedView load_view(const char* file) {
    const auto directory = executable_directory() / "views";
    return take(authoring::Runtime::load_view(read_file(directory / file), file, [&](std::string_view imported) {
        return std::optional(read_file(directory / path_of(std::string(imported))));
    }));
}

} // namespace

void Application::create_panels() {
    open_menu = runtime->state("open-menu", std::string());
    open_prim_menu = runtime->state("open-prim-menu", std::string());
    open_prim_submenus = runtime->state("open-prim-submenus", std::vector<std::string>{});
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
        *runtime, "viewport", [this] { return viewport.can_pick(); }, [this](double x, double y) { return pick(x, y); },
        [this](workbench::Command command) { requested.push_back(std::move(command)); });
    agent_panel.emplace(*runtime, load_view("agent.kumihimo"),
                        [this](std::uint64_t id, bool approved) { decisions.emplace_back(id, approved); });
    listening = runtime->state("listening", false);
}

void Application::mount_window() {
    auto view = load_view("window.kumihimo");
    top_height = runtime->state("top_height", 440.f);
    view.bind("top_height", *top_height);
    view.bind("prims_width", runtime->state("prims_width", 520.f));
    view.bind("properties_width", runtime->state("properties_width", 600.f));
    const auto command = [&](const char* id, const char* label, std::function<void(authoring::Change&)> run,
                             authoring::Value<bool> enabled = true) {
        view.command(
            id, take(runtime->command(authoring::Command(id, label).enabled(std::move(enabled)).run(std::move(run)))));
    };
    // Those in the menus, whose shortcuts request them too. Each closes the menu it was chosen from.
    const auto item = [&](const char* id, const char* label, std::function<void()> run,
                          authoring::Value<bool> enabled = true) {
        const auto close_and_run = [this, run = std::move(run)](authoring::Change& change) {
            close_menus(change);
            run();
        };
        command(id, label, close_and_run, std::move(enabled));
    };
    item("stage.open", "Open", [this] { choosing = true; });
    item("stage.reopen", "Reopen Stage", [this] { requested.push_back(workbench::ReopenStage{}); });
    item("stage.reload", "Reload All Layers", [this] { requested.push_back(workbench::ReloadLayers{}); });
    loadable = runtime->state("loadable", workbench.selection_loadable());
    const auto load = [this](bool loaded) { requested.push_back(workbench::LoadPrims{workbench.selection(), loaded}); };
    item("prims.load", "Load", [load] { load(true); }, *loadable);
    item("prims.unload", "Unload", [load] { load(false); }, *loadable);
    can_activate = runtime->state("can-activate", workbench.selection_can_become(true));
    can_deactivate = runtime->state("can-deactivate", workbench.selection_can_become(false));
    const auto activate = [this](bool active) {
        requested.push_back(workbench::ActivatePrims{workbench.selection(), active});
    };
    item("prims.activate", "Activate", [activate] { activate(true); }, *can_activate);
    item("prims.deactivate", "Deactivate", [activate] { activate(false); }, *can_deactivate);
    has_visibility = runtime->state("has-visibility", workbench.selection_has_visibility());
    visibility_set = runtime->state("visibility-set", workbench.selection_has_session_visibility());
    const auto set_visibility = [this](workbench::Visibility visibility) {
        return [this, visibility] { requested.push_back(workbench::SetVisibility{workbench.selection(), visibility}); };
    };
    using enum workbench::Visibility;
    item("prims.make_visible", "Make Visible", set_visibility(visible), *has_visibility);
    item("prims.vis_only", "Vis Only", set_visibility(only), *has_visibility);
    item("prims.make_invisible", "Make Invisible", set_visibility(invisible), *has_visibility);
    item("prims.remove_visibility", "Remove Session Visibility", set_visibility(from_files), *visibility_set);
    item("prims.reset_visibility", "Reset All Session Visibility",
         [this] { requested.push_back(workbench::ResetVisibility{}); });
    item("app.quit", "Quit", [this] { window.close(); });
    // Opens the menu, or closes it while it is open.
    const auto menu = [&](const char* id, const char* label, const char* key, Text& open) {
        command(id, label, [this, &open, key](authoring::Change& change) {
            const auto next = open->read() == key ? std::string() : std::string(key);
            view_menu->close(change);
            close_menus(change);
            change.set(*open, next);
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
        close_menus(change);
        view_menu->close(change);
        change.set(*viewer_only, !viewer_only->read());
    });
    view.bind("scene_open", scene->open());
    menu("menu.agent", "Agent menu", "agent", open_menu);
    item("agent.listen", "Let Agents Connect", [this] { switch_listening = true; });
    view.bind("listening", *listening);
    menu("menu.show", "Show menu", "show", open_prim_menu);
    command("menu.depth", "Prim View Depth", [this](authoring::Change& change) {
        change.set(*open_prim_submenus,
                   open_prim_submenus->read().empty() ? std::vector<std::string>{"depth"} : std::vector<std::string>{});
    });
    view.list("open_prim_submenus", authoring::Value<std::vector<std::string>>(*open_prim_submenus));
    view.command("prims.depth",
                 take(runtime->command(authoring::Command("prims.depth", "Prim View Depth")
                                           .parameter({.name = "level", .type = kumihimo::CommandParameterType::string})
                                           .run([this](authoring::Change& change) {
                                               close_menus(change);
                                               const auto& level =
                                                   std::get<std::string>(change.arguments().at("level"));
                                               requested.push_back(workbench::ExpandToDepth{
                                                   level == "all" ? workbench::ExpandToDepth::all : std::stoi(level)});
                                           }))));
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
    display_names_used = runtime->state("display-names-used", workbench.uses_display_names());
    view.bind("display_names_used", *display_names_used);
    item("prims.use_display_names", "Use Display Name",
         [this] { requested.push_back(workbench::UseDisplayNames{!workbench.uses_display_names()}); });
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
    show_prim_browsing();
}

void Application::close_menus(authoring::Change& change) {
    change.set(*open_menu, std::string());
    change.set(*open_prim_menu, std::string());
    change.set(*open_prim_submenus, std::vector<std::string>{});
}

void Application::show_title() {
    window.set_title(path_of(workbench.stage()->GetRootLayer()->GetDisplayName()).wstring() + L" - KumiUSD");
}

void Application::show_diagnostics(const std::vector<usd::Diagnostic>& diagnostics, Origin source,
                                   std::string_view command) {
    for (const auto& diagnostic : diagnostics) std::cerr << diagnostic.message << '\n';
    keep(diagnostics, source, command);
    const auto text = summarize(diagnostics);
    if (message->read() == text) return;
    take(runtime->update([&](authoring::Change& change) { change.set(*message, text); }));
    changed = true;
}

void Application::show_editable() {
    const std::array shown{std::pair(&*loadable, workbench.selection_loadable()),
                           std::pair(&*can_activate, workbench.selection_can_become(true)),
                           std::pair(&*can_deactivate, workbench.selection_can_become(false)),
                           std::pair(&*has_visibility, workbench.selection_has_visibility()),
                           std::pair(&*visibility_set, workbench.selection_has_session_visibility())};
    if (std::ranges::all_of(shown, [](const auto& item) { return item.first->read() == item.second; })) return;
    take(runtime->update([&](authoring::Change& change) {
        for (const auto& [signal, value] : shown) change.set(*signal, value);
    }));
    changed = true;
}

void Application::show_prim_browsing() {
    const auto shown = [&](std::size_t i) { return workbench.prim_kinds().*prim_kinds[i].shown; };
    bool same = display_names_used->read() == workbench.uses_display_names();
    for (std::size_t i = 0; i < prim_kinds.size(); ++i) same &= kinds_shown[i]->read() == shown(i);
    if (same) return;
    take(runtime->update([&](authoring::Change& change) {
        for (std::size_t i = 0; i < prim_kinds.size(); ++i) change.set(*kinds_shown[i], shown(i));
        change.set(*display_names_used, workbench.uses_display_names());
    }));
    changed = true;
}

void Application::show_prim_info() {
    std::string text;
    for (const auto& line : pick_input->under_pointer(workbench)) text += (text.empty() ? "" : "\n") + line;
    if (prim_info->read() == text) return;
    take(runtime->update([&](authoring::Change& change) { change.set(*prim_info, text); }));
    changed = true;
}

void Application::show_scene() {
    const auto now = std::chrono::steady_clock::now();
    if (workbench.animating() && now - scene_shown < std::chrono::milliseconds(100)) return;
    look_into_hydra(true);
    scene_shown = now;
}

void Application::look_into_hydra(bool follow) {
    if (shown_frame && shown_frame->revision == workbench.revision()) changed |= scene->show(follow);
}

void Application::show_heads_up() {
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

void Application::show_time() {
    changed |= properties->show(workbench);
    changed |= inspector->show(workbench);
    changed |= timeline->show(workbench);
    time_shown = std::chrono::steady_clock::now();
}

} // namespace kumiusd
