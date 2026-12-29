#pragma once

#include "frame_report.hpp"
#include "options.hpp"
#include "viewport.hpp"
#include <agent/connection.hpp>
#include <automation/agent.hpp>
#include <automation/command_trace.hpp>
#include <hgi_vulkan/device.hpp>
#include <inspection/observer.hpp>
#include <ui/agent_panel.hpp>
#include <ui/camera_frame.hpp>
#include <ui/camera_input.hpp>
#include <ui/camera_panel.hpp>
#include <ui/debug_flags_dialog.hpp>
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
#include <kumihimo/fonts_builtin/builtin_font_shaper.hpp>
#include <kumihimo/style/widget_tokens.hpp>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kumiusd {

using Origin = inspection::LoggedDiagnostic::Source; // Of a message.
using workbench::Source;                             // Of a command.

// Executes a command that must succeed, such as one that the command line asked for.
void require(workbench::Workbench& workbench, workbench::Command command, Source source = Source::test,
             inspection::DiagnosticLog* log = nullptr);

inline constexpr VkExtent2D initial_size{1280, 840}; // Of the window's content, without a display scale.

// The items of the Show menu.
struct PrimKindItem {
    const char *name, *label;
    bool workbench::PrimKinds::* shown;
};
inline constexpr std::array prim_kinds{
    PrimKindItem{"inactive", "Show inactive prims", &workbench::PrimKinds::inactive},
    PrimKindItem{"prototypes", "Show prototype prims", &workbench::PrimKinds::prototypes},
    PrimKindItem{"undefined", "Show undefined prims", &workbench::PrimKinds::undefined},
    PrimKindItem{"abstract", "Show abstract prims", &workbench::PrimKinds::abstract},
};

hydra::View view_of(const workbench::Workbench&);

// The window with a stage. The state is the workbench's; the UI only shows it and requests commands. The files in
// application/ have its parts. The native tests operate it as a person does, and look at the same members.
class Application : public inspection::Host {
public:
    explicit Application(const Options&);

    // Turns of the main loop, and commands.
    void run();
    // Takes in what changed on the stage since the last frame.
    void settle();
    // Executes the commands that the UI requested, and shows the resulting state.
    void execute_requested();
    // Shows what a command that has just run said, and what is new after it.
    void show_result(const workbench::Command& command, std::vector<usd::Diagnostic> diagnostics);
    // Shows the state after commands, or after input that may have requested none.
    void show_executed(bool any);
    // Takes in that another instance of a renderer draws from now on: of another one, or for another stage.
    void follow_renderer();
    // Repeats recorded commands, starting with the same stage at the given place, and tells what went otherwise.
    std::vector<automation::Difference> repeat(const std::vector<automation::TraceEntry>& entries,
                                               const std::string& stage);
    // Prints and keeps the errors of OpenUSD and the graphics API since the last call.
    void report_errors();
    void keep(const std::vector<usd::Diagnostic>& diagnostics, Origin source, std::string_view command = {});

    // Input: application/input.cpp.
    void dispatch_input();
    // Copies or saves the image in the view, as it is without what the UI shows over it.
    void take_image(ui::ViewMenu::ImageRequest wanted);

    // What the panels show: application/ui.cpp.
    void show_title();
    // Prints diagnostics, keeps them to be observed, and shows them until the next command.
    void show_diagnostics(const std::vector<usd::Diagnostic>& diagnostics, Origin source,
                          std::string_view command = {});
    // Enables the menu items that change the selected prims, or disables them.
    void show_editable();
    // Checks the menu items for what the prim tree shows.
    void show_prim_browsing();
    // Tells about the prim under the pointer. Call after a frame, whose image it reads.
    void show_prim_info();
    // Shows in the scene debugger what the last frame changed in Hydra. While time passes, that waits as show_time() does.
    void show_scene();
    // Until a frame has shown a change of the stage, Hydra still refers to prims that may be gone.
    void look_into_hydra(bool follow);
    // Shows what the workbench has and what was last measured over the view.
    void show_heads_up();
    // Shows what depends on the time.
    void show_time();

    // Agents: application/agents.cpp.
    // Lets agents connect, or ends that. What they may do stays as a person chose it.
    void listen(bool now);
    // Carries out what a person chose in the window about agents.
    void decide_for_agents();
    // Answers an agent that asked for something. Call when the workbench is settled, between frames.
    void answer_agents();
    void show_agents();

    // The scene and its presentation: application/frame.cpp.
    // Presents one frame. False when the window has no area to show it in.
    bool frame(win32::Capture* capture = nullptr);
    // What the last frame shows at a position in the viewport, from 0 to 1.
    std::optional<workbench::Hit> pick(double x, double y);
    // Highlights the selected prims, except while time passes, as usdview does at first. The stage's root is not
    // highlighted either. For renderers other than Storm, OpenUSD reads the IDs of every highlighted image back and
    // uploads another image, which is slow enough to disturb a moving camera, so the highlight waits until it rests.
    void highlight_selection();

    // What was measured, for people and programs: application/measurements.cpp.
    // Shows the medians of the frames since the last call. The next frame presents them.
    void show_report();
    inspection::Observed<inspection::Frame> last_frame() const override;
    inspection::Observed<inspection::Presentation> presentation() const override;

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
    std::optional<kumihimo::authoring::Runtime> runtime;
    using Text = std::optional<kumihimo::Signal<std::string>>;
    // What the status bar shows: the presentation path, CPU times and GPU times.
    using Status = std::array<kumihimo::Signal<std::string>, 3>;
    std::optional<kumihimo::Signal<bool>> viewer_only; // Whether the window leaves out the panels around the scene.
    std::optional<kumihimo::authoring::LoadedView> scene_view;
    std::optional<kumihimo::Signal<std::vector<std::string>>> open_prim_submenus;
    Text open_menu, open_prim_menu;                 // The key of each menu bar's open menu; empty while all are closed.
    std::optional<kumihimo::Signal<bool>> loadable; // Whether a selected prim is.
    std::optional<kumihimo::Signal<bool>> can_activate, can_deactivate; // Whether that would change a selected prim.
    std::optional<kumihimo::Signal<bool>> has_visibility;               // Whether a selected prim's can be changed.
    std::optional<kumihimo::Signal<bool>> visibility_set; // Whether the session says something about a selected prim's.
    std::array<std::optional<kumihimo::Signal<bool>>, prim_kinds.size()> kinds_shown;
    std::optional<kumihimo::Signal<bool>> display_names_used;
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

    // The two steps of the constructor that make the user interface: its panels, and the window's view around them.
    void create_panels();
    void mount_window();
    // Those of the menu bars for the window and for the prim tree.
    void close_menus(kumihimo::authoring::Change&);

    RendererUse renderer_use(const pxr::VtDictionary& statistics) const;
    static inspection::Observed<inspection::Presentation::Transfers>
    observe_transfers(const pxr::VtDictionary& statistics);
    inspection::Observed<inspection::Presentation::Memory> observe_memory(const pxr::VtDictionary& statistics) const;
    // Of the frame that the presenter last found completed, which it had to wait for anyway.
    inspection::Observed<inspection::Presentation::Timings> observe_timings() const;
    // What the renderer reports about the frame it just rendered, but nothing if it reused an earlier one.
    std::optional<RendererTimings> new_renderer_timings();
    kumihimo::ExternalTextureRequest viewport_request(float scale) const;
    // The command that a key requests, as in usdview, or null, also if it is disabled now.
    // window/application_menu.kumihimo shows these keys.
    const char* shortcut(const kumihimo::KeyDown& key, const kumihimo::authoring::RuntimeUpdate& update) const;
    // Beside the stage, and as usdview names it: by the stage, the camera and the time.
    std::filesystem::path suggested_image() const;
    // Lets the user choose a stage, starting beside the current one.
    std::optional<std::filesystem::path> ask_for_stage() const;
};

} // namespace kumiusd
