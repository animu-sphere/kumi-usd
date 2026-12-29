#include "application.hpp"
#include "files.hpp"
#include <ui/dispatch.hpp>
#include <kumihimo/default_fonts/font_roles.hpp>
#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kumiusd {

namespace authoring = kumihimo::authoring;
using ui::take;

void require(workbench::Workbench& workbench, workbench::Command command, Source source,
             inspection::DiagnosticLog* log) {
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

namespace {

workbench::Workbench open_workbench(workbench::OpenStage command, inspection::DiagnosticLog& log,
                                    std::optional<automation::TraceRecorder>& recorder) {
    workbench::Workbench result;
    if (recorder) recorder->record(result);
    require(result, std::move(command), Source::command_line, &log);
    require(result, workbench::SetPlaying{true}, Source::command_line);
    return result;
}

} // namespace

Application::Application(const Options& options)
    : recorder(options.trace.empty() ? std::nullopt : std::make_optional<automation::TraceRecorder>(options.trace)),
      payloads(options.payloads),
      workbench(open_workbench({options.stage, options.camera, options.payloads, options.mask}, log, recorder)),
      window(L"KumiUSD", initial_size.width, initial_size.height),
      device{hgi.instance(), hgi.physical_device(), hgi.device(), hgi.graphics_queue(), hgi.graphics_queue_family()},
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
    create_panels();
    if (!options.agents.empty()) agents_name = options.agents;
    if (recorder) recorder->record(agent);
    agent.show_with([this](const workbench::Command& command, const workbench::Result& result) {
        show_result(command, result.diagnostics);
        show_executed(true);
    });
    mount_window();
    window.ignores_user = options.smoke || !options.scene_test.empty();
    window.redraw = [this] { frame(); };
    show_title();
    if (!options.agents.empty()) listen(true);
}

void Application::run() {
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

void Application::settle() {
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

void Application::execute_requested() {
    const bool any = !requested.empty();
    for (const auto& command : std::exchange(requested, {})) {
        const auto result = workbench.execute({command, {}, Source::person});
        show_result(command, result.diagnostics);
    }
    show_executed(any);
}

void Application::show_result(const workbench::Command& command, std::vector<usd::Diagnostic> diagnostics) {
    const bool slow = workbench::kind(command) != workbench::Kind::view_state;
    for (auto& diagnostic : workbench.take_diagnostics()) diagnostics.push_back(std::move(diagnostic));
    show_diagnostics(diagnostics, Origin::command, workbench::id(command));
    blocked |= slow;
    if (slow) show_title();
    changed = true;
}

void Application::show_executed(bool any) {
    follow_renderer();
    changed |= prims->show(workbench);
    changed |= renderer_dialog->show(workbench);
    changed |= debug_flags->show();
    look_into_hydra(false);                // What a person chose in it. What Hydra changed comes with the frames.
    changed |= view_menu->show(workbench); // Also when it opens, which requests no command.
    changed |= camera_panel->show(workbench);
    if (any) {
        show_editable();
        show_prim_browsing();
        show_time();
        show_heads_up();
    } else {
        changed |= inspector->show(workbench); // Another of its tabs may be chosen, which requests no command.
    }
}

void Application::follow_renderer() {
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

std::vector<automation::Difference> Application::repeat(const std::vector<automation::TraceEntry>& entries,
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

void Application::report_errors() {
    std::vector<usd::Diagnostic> errors;
    for (auto& error : hgi.take_errors()) {
        std::cerr << error << '\n';
        errors.push_back({usd::Diagnostic::Severity::error, std::move(error)});
    }
    keep(errors, Origin::graphics);
}

void Application::keep(const std::vector<usd::Diagnostic>& diagnostics, Origin source, std::string_view command) {
    for (const auto& [severity, text] : diagnostics)
        log.add({.source = source,
                 .command = command,
                 .severity = severity,
                 .message = text,
                 .revision = workbench.revision(),
                 .frame = presenter.counters().frames});
}

} // namespace kumiusd
