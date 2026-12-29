#include "../application.hpp"
#include "../files.hpp"
#include <ui/dispatch.hpp>
#include <win32/file_dialog.hpp>
#include <win32/image_output.hpp>
#pragma warning(push, 0)
#include <pxr/usd/sdf/layer.h>
#pragma warning(pop)
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace kumiusd {

namespace authoring = kumihimo::authoring;
using ui::take;

void Application::dispatch_input() {
    for (const auto& event : window.take_input()) {
        if (timeline->handle(event)) {
            execute_requested();
            continue;
        }
        const auto update = ui::dispatch(*runtime, event);
        camera_input->handle(event, update, workbench);
        pick_input->handle(event, update, workbench);
        view_menu->handle(event, update, workbench);
        if (const auto* key = std::get_if<kumihimo::KeyDown>(&event.data)) {
            if (const auto* command = shortcut(*key, update))
                changed |= take(runtime->invoke(command, {}, kumihimo::CommandSource::keyboard)).replaced;
            using enum kumihimo::Key;
            // As the submenu Prim View Depth shows them.
            if (key->modifiers == kumihimo::Modifiers{.alt = true} && key->key >= digit0 && key->key <= digit9 &&
                !key->repeat && !update.consumed) {
                const auto level = key->key == digit9 ? "all" : std::to_string(int(key->key) - int(digit0));
                changed |= take(runtime->invoke("prims.depth", {{"level", level}}, kumihimo::CommandSource::keyboard))
                               .replaced;
            }
        }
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

const char* Application::shortcut(const kumihimo::KeyDown& key, const authoring::RuntimeUpdate& update) const {
    using kumihimo::Key;
    if (key.repeat || update.consumed) return nullptr;
    constexpr kumihimo::Modifiers shift{.shift = true}, control{.control = true}, alt{.alt = true},
        both{.shift = true, .control = true};
    if (key.modifiers == control && key.key == Key::o) return "stage.open";
    if (key.modifiers == control && key.key == Key::q) return "app.quit";
    if (key.modifiers == control && key.key == Key::r) return "stage.reload";
    if (key.modifiers == both && key.key == Key::r) return "stage.reopen";
    if (key.modifiers == kumihimo::Modifiers{} && key.key == Key::f11) return "window.viewer";
    if (key.modifiers == control && key.key == Key::h) return has_visibility->read() ? "prims.make_invisible" : nullptr;
    if (key.modifiers == alt && key.key == Key::h) return has_visibility->read() ? "prims.vis_only" : nullptr;
    if (key.modifiers == control && key.key == Key::u)
        return visibility_set->read() ? "prims.remove_visibility" : nullptr;
    // A text field takes these as letters.
    if (key.modifiers == shift && !update.claimed) {
        if (key.key == Key::i) return "pick.info";
        if (key.key == Key::h) return has_visibility->read() ? "prims.make_visible" : nullptr;
        if (key.key == Key::u) return "prims.reset_visibility";
    }
    // A focused control takes Space for itself.
    if (key.modifiers == kumihimo::Modifiers{} && key.key == Key::space && !update.claimed) return "playback.toggle";
    return nullptr;
}

std::optional<std::filesystem::path> Application::ask_for_stage() const {
    return win32::choose_file(window.handle(), L"Stages", usd::stage_extensions(),
                              path_of(workbench.stage()->GetRootLayer()->GetRealPath()).parent_path().make_preferred());
}

void Application::take_image(ui::ViewMenu::ImageRequest wanted) {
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

std::filesystem::path Application::suggested_image() const {
    const auto layer = workbench.stage()->GetRootLayer();
    std::array<char, 32> frame{};
    std::snprintf(frame.data(), frame.size(), "_%04.0f.png", std::trunc(workbench.time()));
    const auto camera = workbench.scene_camera().GetName();
    auto name = path_of(layer->GetDisplayName()).stem();
    name += path_of((camera.empty() ? "" : "_" + camera) + frame.data());
    return path_of(layer->GetRealPath()).parent_path().make_preferred() / name;
}

} // namespace kumiusd
