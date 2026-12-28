#include <ui/dispatch.hpp>
#include <ui/view_menu.hpp>
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::Background;
using workbench::CameraMask;
using workbench::Complexity;
using workbench::DisplaySettings;
using workbench::PickMode;
using workbench::Shading;

namespace {

constexpr std::size_t camera_limit = 20; // As many as usdview lists.

// The keys of the menus' items for the values that they choose.
template<class T> struct Choice {
    std::string_view key;
    T value;
};
constexpr std::array shadings{Choice{"wireframe", Shading::wireframe},
                              Choice{"wireframe_on_surface", Shading::wireframe_on_surface},
                              Choice{"smooth", Shading::smooth},
                              Choice{"flat", Shading::flat},
                              Choice{"points", Shading::points},
                              Choice{"geometry", Shading::geometry},
                              Choice{"geometry_smooth", Shading::geometry_smooth},
                              Choice{"geometry_flat", Shading::geometry_flat}};
constexpr std::array complexities{Choice{"low", Complexity::low}, Choice{"medium", Complexity::medium},
                                  Choice{"high", Complexity::high}, Choice{"very_high", Complexity::very_high}};
constexpr std::array masks{Choice{"none", CameraMask::none}, Choice{"partial", CameraMask::partial},
                           Choice{"full", CameraMask::full}};
constexpr std::array backgrounds{Choice{"black", Background::black}, Choice{"dark_grey", Background::dark_grey},
                                 Choice{"light_grey", Background::light_grey}, Choice{"white", Background::white}};
constexpr std::array pick_modes{Choice{"prims", PickMode::prims}, Choice{"models", PickMode::models},
                                Choice{"instances", PickMode::instances}, Choice{"prototypes", PickMode::prototypes}};

template<class Choices, class T> std::string key_of(const Choices& choices, T value) {
    const auto found = std::ranges::find_if(choices, [&](const auto& choice) { return choice.value == value; });
    return found == choices.end() ? std::string() : std::string(found->key);
}

// The settings that are on or off, by their names in the view.
struct Switch {
    std::string_view name;
    bool& (*of)(DisplaySettings&);
};
constexpr std::array switches{
    Switch{"guides", [](DisplaySettings& display) -> bool& { return display.purposes.guide; }},
    Switch{"proxies", [](DisplaySettings& display) -> bool& { return display.purposes.proxy; }},
    Switch{"renders", [](DisplaySettings& display) -> bool& { return display.purposes.render; }},
    Switch{"boxes", [](DisplaySettings& display) -> bool& { return display.boxes.shown; }},
    Switch{"aligned_boxes", [](DisplaySettings& display) -> bool& { return display.boxes.aligned; }},
    Switch{"oriented_boxes", [](DisplaySettings& display) -> bool& { return display.boxes.oriented; }},
    Switch{"playback_boxes", [](DisplaySettings& display) -> bool& { return display.boxes.during_playback; }},
    Switch{"scene_lights", [](DisplaySettings& display) -> bool& { return display.lights.scene; }},
    Switch{"camera_light", [](DisplaySettings& display) -> bool& { return display.lights.camera; }},
    Switch{"dome_light", [](DisplaySettings& display) -> bool& { return display.lights.dome; }},
    Switch{"dome_visible", [](DisplaySettings& display) -> bool& { return display.lights.dome_visible; }},
    Switch{"auto_clipping", [](DisplaySettings& display) -> bool& { return display.clipping.automatic; }},
    Switch{"camera_line", [](DisplaySettings& display) -> bool& { return display.guides.frame; }},
    Switch{"reticles_inside", [](DisplaySettings& display) -> bool& { return display.guides.reticles_inside; }},
    Switch{"reticles_outside", [](DisplaySettings& display) -> bool& { return display.guides.reticles_outside; }},
    Switch{"hud", [](DisplaySettings& display) -> bool& { return display.heads_up.shown; }},
    Switch{"hud_subtree", [](DisplaySettings& display) -> bool& { return display.heads_up.subtree; }},
    Switch{"hud_camera", [](DisplaySettings& display) -> bool& { return display.heads_up.camera; }},
    Switch{"hud_performance", [](DisplaySettings& display) -> bool& { return display.heads_up.performance; }},
    Switch{"hud_gpu", [](DisplaySettings& display) -> bool& { return display.heads_up.gpu; }},
};

std::vector<authoring::ViewRecord> renderer_items(const std::vector<workbench::RendererChoice>& choices) {
    std::vector<authoring::ViewRecord> result;
    for (const auto& [id, name] : choices) result.push_back({{"id", id.GetString()}, {"name", name}});
    return result;
}

std::vector<authoring::ViewRecord> output_items(const pxr::TfTokenVector& outputs) {
    std::vector<authoring::ViewRecord> result;
    for (const auto& output : outputs) result.push_back({{"name", output.GetString()}});
    return result;
}

std::vector<authoring::ViewRecord> flag_items(const std::vector<workbench::RendererSetting>& settings) {
    std::vector<authoring::ViewRecord> result;
    for (const auto& setting : settings)
        if (const auto* on = std::get_if<bool>(&setting.value))
            result.push_back({{"key", setting.key.GetString()}, {"label", setting.name}, {"on", *on}});
    return result;
}

// Null if the renderer cannot do it.
std::optional<workbench::Command> toggle_pause(const workbench::Renderer* renderer) {
    if (!renderer || !renderer->can_pause()) return {};
    return workbench::PauseRenderer{!renderer->paused()};
}
std::optional<workbench::Command> toggle_stop(const workbench::Renderer* renderer) {
    if (!renderer || !renderer->can_stop()) return {};
    return workbench::StopRenderer{!renderer->stopped()};
}

// The name of each camera, or its path if another has the same name.
std::vector<authoring::ViewRecord> camera_items(const pxr::SdfPathVector& cameras) {
    std::vector<authoring::ViewRecord> result;
    const auto listed = std::min(cameras.size(), camera_limit);
    for (std::size_t i = 0; i < listed; ++i) {
        const auto same = std::ranges::count_if(
            cameras, [&](const pxr::SdfPath& other) { return other.GetNameToken() == cameras[i].GetNameToken(); });
        result.push_back(
            {{"path", cameras[i].GetString()}, {"label", same > 1 ? cameras[i].GetString() : cameras[i].GetName()}});
    }
    return result;
}

} // namespace

ViewMenu::ViewMenu(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit, Request request,
                   OpenSettings open_settings, kumihimo::Signal<bool> camera_panel)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)),
      open_(runtime.state("open-view-menu", std::string())),
      submenus_(runtime.state("open-view-submenus", std::vector<std::string>{})),
      camera_items_(runtime.state("scene-cameras", Records{})), renderer_items_(runtime.state("renderers", Records{})),
      output_items_(runtime.state("outputs", Records{})), flag_items_(runtime.state("renderer-flags", Records{})) {
    using Run = std::function<void(authoring::Change&)>;
    const auto command = [&](const char* id, const char* label, Run run, const char* parameter = nullptr,
                             authoring::Value<bool> enabled = true) {
        authoring::Command made(id, label);
        if (parameter) made.parameter({.name = parameter, .type = kumihimo::CommandParameterType::string});
        view_.command(id, take(runtime_.command(made.enabled(std::move(enabled)).run(std::move(run)))));
    };
    // Those of the items, which also close the menu.
    const auto item = [&](const char* id, const char* label, Run run, const char* parameter = nullptr,
                          authoring::Value<bool> enabled = true) {
        command(
            id, label,
            [this, run = std::move(run)](authoring::Change& change) {
                close(change);
                run(change);
            },
            parameter, std::move(enabled));
    };
    // One that chooses among the values of `choices` by the key in its argument.
    const auto choice = [&](const char* id, const char* label, const char* parameter, const auto& choices,
                            auto command_for) {
        item(
            id, label,
            [this, parameter, &choices, command_for](authoring::Change& change) {
                const auto& key = std::get<std::string>(change.arguments().at(parameter));
                const auto found = std::ranges::find_if(choices, [&](const auto& each) { return each.key == key; });
                if (found != choices.end()) submit_(command_for(found->value));
            },
            parameter);
    };
    const auto menu = [&](const char* id, const char* label, const char* key) {
        command(id, label, [this, key](authoring::Change& change) {
            const auto next = open_.read() == key ? std::string() : std::string(key);
            close(change);
            change.set(open_, next);
        });
    };
    menu("menu.renderer", "Renderer menu", "renderer");
    menu("menu.display", "Display menu", "display");
    menu("menu.select", "Select menu", "select");
    menu("menu.camera", "Camera menu", "camera");
    menu("menu.lights", "Lights menu", "lights");
    command(
        "menu.view_submenu", "Submenu of the viewport",
        [this](authoring::Change& change) {
            const auto& name = std::get<std::string>(change.arguments().at("name"));
            const std::vector next{name};
            change.set(submenus_, submenus_.read() == next ? std::vector<std::string>{} : next);
        },
        "name");
    choice("view.shading", "Shading mode", "mode", shadings,
           [](Shading value) { return workbench::SetShading{value}; });
    choice("view.complexity", "Complexity", "level", complexities,
           [](Complexity value) { return workbench::SetComplexity{value}; });
    choice("view.background", "Background color", "color", backgrounds,
           [](Background value) { return workbench::SetBackground{value}; });
    choice("view.camera_mask", "Camera masking", "mode", masks, [this](CameraMask value) {
        auto guides = display_.guides;
        guides.mask = value;
        return workbench::ShowCameraGuides{guides};
    });
    choice("pick.mode", "What a click selects", "mode", pick_modes,
           [](PickMode value) { return workbench::SetPickMode{value}; });
    item(
        "view.toggle", "Display setting",
        [this](authoring::Change& change) { toggle(std::get<std::string>(change.arguments().at("setting"))); },
        "setting");
    item("pick.info", "Show rollover prim info",
         [this](authoring::Change&) { submit_(workbench::ShowPrimInfo{!prim_info_}); });
    item(
        "camera.use", "Select camera",
        [this](authoring::Change& change) {
            const auto& path = std::get<std::string>(change.arguments().at("path"));
            submit_(workbench::UseCamera{path.empty() ? pxr::SdfPath() : pxr::SdfPath(path)});
        },
        "path");
    for (const char* name :
         {"shading", "complexity", "background", "mask", "picks", "camera", "more_cameras", "renderer", "output"}) {
        texts_.emplace(name, runtime_.state(std::string("view-") + name, std::string()));
        view_.value(name, texts_.at(name));
    }
    const auto add_switch = [&](std::string name) {
        const auto state = runtime_.state("view-" + name, false);
        view_.bind(name, state);
        switches_.emplace(std::move(name), state);
    };
    for (const auto& each : switches) add_switch(std::string(each.name));
    add_switch("prim_info");
    for (const char* name :
         {"camera_selected", "former_view", "has_settings", "can_pause", "can_stop", "paused", "stopped"})
        add_switch(name);
    item(
        "renderer.use", "Hydra renderer",
        [this](authoring::Change& change) {
            submit_(workbench::UseRenderer{pxr::TfToken(std::get<std::string>(change.arguments().at("id")))});
        },
        "id");
    item(
        "view.aov", "Hydra AOV",
        [this](authoring::Change& change) {
            submit_(workbench::ShowOutput{pxr::TfToken(std::get<std::string>(change.arguments().at("name")))});
        },
        "name");
    item(
        "renderer.toggle", "Hydra setting",
        [this](authoring::Change& change) {
            const auto& key = std::get<std::string>(change.arguments().at("key"));
            for (const auto& flag : flag_items_.read())
                if (std::get<std::string>(flag.at("key")) == key)
                    submit_(workbench::SetRendererSettings{{{pxr::TfToken(key), !std::get<bool>(flag.at("on"))}}});
        },
        "key");
    item("renderer.settings", "More Hydra settings", std::move(open_settings));
    // The menu is open, so what it shows is current.
    item(
        "renderer.pause", "Pause Render",
        [this](authoring::Change&) { submit_(workbench::PauseRenderer{!switches_.at("paused").read()}); }, nullptr,
        switches_.at("can_pause"));
    item(
        "renderer.stop", "Stop Render",
        [this](authoring::Change&) { submit_(workbench::StopRenderer{!switches_.at("stopped").read()}); }, nullptr,
        switches_.at("can_stop"));
    item(
        "camera.use_selected", "Set as active camera",
        [this](authoring::Change&) { submit_(workbench::UseCamera{selected_camera_}); }, nullptr,
        switches_.at("camera_selected"));
    item("camera.frame", "Frame Selected", [this](authoring::Change&) { submit_(workbench::FrameSelection{}); });
    item(
        "camera.toggle_framed", "Toggle Framed View",
        [this](authoring::Change&) { submit_(workbench::ToggleFramedView{}); }, nullptr, switches_.at("former_view"));
    item("camera.reset", "Reset View", [this](authoring::Change&) { submit_(workbench::ResetCamera{}); });
    item("camera.adjust", "Adjust Free Camera",
         [camera_panel](authoring::Change& change) { change.set(camera_panel, !camera_panel.read()); });
    view_.bind("adjusting_camera", camera_panel);
    item("image.copy", "Copy viewer image", [request](authoring::Change&) { request(ImageRequest::copy); });
    item("image.save", "Save viewer image", [request](authoring::Change&) { request(ImageRequest::save); });
    view_.value("open", open_)
        .list("submenus", authoring::Value<std::vector<std::string>>(submenus_))
        .list("cameras", authoring::Value<Records>(camera_items_))
        .list("renderers", authoring::Value<Records>(renderer_items_))
        .list("outputs", authoring::Value<Records>(output_items_))
        .list("flags", authoring::Value<Records>(flag_items_));
}

authoring::Element ViewMenu::compose() const { return take(view_.compose()); }

void ViewMenu::close(authoring::Change& change) {
    change.set(open_, std::string());
    change.set(submenus_, std::vector<std::string>{});
}

void ViewMenu::toggle(const std::string& setting) {
    const auto found = std::ranges::find(switches, setting, &Switch::name);
    if (found == switches.end()) return;
    auto next = display_;
    auto& value = found->of(next);
    value = !value;
    if (next.purposes != display_.purposes) submit_(workbench::ShowPurposes{next.purposes});
    if (next.boxes != display_.boxes) submit_(workbench::ShowBoundingBoxes{next.boxes});
    if (next.lights != display_.lights) submit_(workbench::SetLights{next.lights});
    if (next.clipping != display_.clipping) submit_(workbench::SetClipping{next.clipping});
    if (next.guides != display_.guides) submit_(workbench::ShowCameraGuides{next.guides});
    if (next.heads_up != display_.heads_up) submit_(workbench::ShowHeadsUp{next.heads_up});
}

// Stays at the ends, as in usdview.
void ViewMenu::step_complexity(int by) {
    const int next = int(display_.complexity) + by;
    if (next >= 0 && next < int(complexities.size())) submit_(workbench::SetComplexity{workbench::Complexity(next)});
}

void ViewMenu::handle(const kumihimo::InputEvent& event, const authoring::RuntimeUpdate& update,
                      const workbench::Workbench& workbench) {
    using kumihimo::Key;
    const auto* key = std::get_if<kumihimo::KeyDown>(&event.data);
    if (!key || key->repeat || update.consumed || !workbench.stage()) return;
    // usdview's Ctrl+= and Ctrl++. Some keyboards have a key for the plus, others type it with Shift.
    constexpr kumihimo::Modifiers control{.control = true}, both{.shift = true, .control = true};
    if (key->key == Key::equal && key->modifiers == both) return step_complexity(1);
    if (key->modifiers != control) return;
    if (key->key == Key::equal || key->key == Key::plus) return step_complexity(1);
    if (key->key == Key::minus) return step_complexity(-1);
    if (key->key == Key::b) return toggle("boxes");
    if (key->key == Key::d) return toggle("hud");
    const auto submit = [&](std::optional<workbench::Command> command) {
        if (command) submit_(std::move(*command));
    };
    if (key->key == Key::p) return submit(toggle_pause(workbench.renderer()));
    if (key->key == Key::backslash) return submit(toggle_stop(workbench.renderer()));
    // usdview's keys. Its 5 is not in use, and its 9 is a mode that KumiUSD does not have.
    constexpr std::array<std::pair<Key, Shading>, 8> modes{{{Key::digit0, Shading::wireframe},
                                                            {Key::digit1, Shading::wireframe_on_surface},
                                                            {Key::digit2, Shading::smooth},
                                                            {Key::digit3, Shading::flat},
                                                            {Key::digit4, Shading::points},
                                                            {Key::digit6, Shading::geometry},
                                                            {Key::digit7, Shading::geometry_smooth},
                                                            {Key::digit8, Shading::geometry_flat}}};
    for (const auto& [digit, mode] : modes)
        if (key->key == digit) submit_(workbench::SetShading{mode});
}

bool ViewMenu::show(const workbench::Workbench& workbench) {
    display_ = workbench.display();
    prim_info_ = workbench.prim_info();
    selected_camera_ = workbench.stage() ? workbench.selected_camera() : pxr::SdfPath();
    std::map<std::string, std::string> texts{{"shading", key_of(shadings, display_.shading)},
                                             {"complexity", key_of(complexities, display_.complexity)},
                                             {"background", key_of(backgrounds, display_.background)},
                                             {"mask", key_of(masks, display_.guides.mask)},
                                             {"picks", key_of(pick_modes, workbench.pick_mode())},
                                             {"camera", workbench.scene_camera().GetString()},
                                             {"output", display_.output.GetString()}};
    std::map<std::string, bool> values{{"prim_info", prim_info_},
                                       {"camera_selected", !selected_camera_.IsEmpty()},
                                       {"former_view", workbench.has_former_view()}};
    for (const auto& each : switches) values[std::string(each.name)] = each.of(display_);
    // Finding them visits the whole stage, so they are only read for a person who may choose one.
    auto cameras = cameras_;
    if (open_.read() == "camera" && workbench.stage()) cameras = workbench.cameras();
    const bool other_cameras = cameras != cameras_;
    if (other_cameras && cameras->size() > camera_limit)
        texts["more_cameras"] = std::to_string(cameras->size() - camera_limit) + " more: select one in the prim tree";
    else if (other_cameras)
        texts["more_cameras"] = "";

    // Likewise only read while they are shown.
    auto renderers = renderer_items_.read(), outputs = output_items_.read(), flags = flag_items_.read();
    if (const auto* renderer = workbench.renderer(); renderer && open_.read() == "renderer") {
        const auto settings = renderer->settings();
        renderers = renderer_items(renderer->choices());
        texts["renderer"] = renderer->id().GetString();
        outputs = output_items(renderer->outputs());
        flags = flag_items(settings);
        values["has_settings"] = !settings.empty();
        values["can_pause"] = renderer->can_pause();
        values["can_stop"] = renderer->can_stop();
        values["paused"] = renderer->paused();
        values["stopped"] = renderer->stopped();
    }
    const bool other_items =
        renderers != renderer_items_.read() || outputs != output_items_.read() || flags != flag_items_.read();

    const auto differs = [](const auto& shown, const auto& wanted) {
        return std::ranges::any_of(wanted,
                                   [&](const auto& each) { return shown.at(each.first).read() != each.second; });
    };
    if (!other_cameras && !other_items && !differs(texts_, texts) && !differs(switches_, values)) return false;
    take(runtime_.update([&](authoring::Change& change) {
        for (const auto& [name, text] : texts) change.set(texts_.at(name), text);
        for (const auto& [name, value] : values) change.set(switches_.at(name), value);
        if (other_cameras) change.set(camera_items_, camera_items(*cameras));
        if (other_items) {
            change.set(renderer_items_, renderers);
            change.set(output_items_, outputs);
            change.set(flag_items_, flags);
        }
    }));
    cameras_ = std::move(cameras);
    return true;
}

} // namespace kumiusd::ui
