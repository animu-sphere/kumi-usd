#pragma once

#include <usd/opened_stage.hpp>
#include <workbench/camera.hpp>
#include <workbench/composition_rows.hpp>
#include <workbench/debug_flags.hpp>
#include <workbench/display.hpp>
#include <workbench/picking.hpp>
#include <workbench/prim_rows.hpp>
#include <workbench/property_rows.hpp>
#include <workbench/renderer.hpp>
#include <workbench/stage_bounds.hpp>
#include <workbench/subtree_counts.hpp>
#include <workbench/value_rows.hpp>
#pragma warning(push, 0)
#include <pxr/usd/sdf/path.h>
#pragma warning(pop)
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace kumiusd::workbench {

// ---- Commands ----------------------------------------------------------------------------------------------------

// What a command needs permission for.
enum class Kind {
    view_state,
    edit, // Changes the stage. So far only its session layer, which is never saved.
    external_access,
};

// The stage is as on disk, also where OpenUSD still has its layers loaded.
struct OpenStage {
    static constexpr std::string_view id = "stage.open";
    static constexpr Kind kind = Kind::external_access;
    std::string path; // UTF-8.
    // The camera prim to view the stage through at first and after a reset. Empty for a free camera that frames the
    // whole stage.
    pxr::SdfPath camera = {};
    bool payloads = true; // Whether to load them.
    // The only prims to include, with their ancestors and descendants. Empty for all. For as long as the stage is open.
    pxr::SdfPathVector mask = {};
};
// Opens the current stage anew, as it is on disk now. Drops edits that were not saved, also those in the session layer.
// Keeps the selection, prim tree, time, playback, its range and the camera, except for prims that no longer exist, and
// also which payloads are loaded and which prims are included.
struct ReopenStage {
    static constexpr std::string_view id = "stage.reopen";
    static constexpr Kind kind = Kind::external_access;
};
// Reads the layers of the current stage again, as they are on disk now. Drops edits to them that were not saved, but
// keeps those in the session layer. Otherwise, the session stays as after reopening.
struct ReloadLayers {
    static constexpr std::string_view id = "stage.reload";
    static constexpr Kind kind = Kind::external_access;
};
// Loads the payloads of prims and of all below them, or unloads them. Leaves out prims that are not loadable, and is
// refused if none is. As in usdview, those are loadable that are active and have a payload or are a model group. The
// pseudo-root counts as such a group.
struct LoadPrims {
    static constexpr std::string_view id = "prims.load";
    static constexpr Kind kind = Kind::external_access; // Payloads are files.
    pxr::SdfPathVector paths;
    bool loaded = true;
};
// Selects a variant in the session layer, over what the files say. An empty one removes the session's selection, so that
// the files decide again. Refused for a prim in an instance, which shares its content with others.
struct SetVariant {
    static constexpr std::string_view id = "variant.set";
    static constexpr Kind kind = Kind::edit;
    pxr::SdfPath prim;
    std::string variant_set;
    std::string variant;
};
// Makes prims visible or invisible, with all below them, in the session layer and at every time. Leaves out prims that
// have no say, and is refused if none has: those must be active and imageable, and not in an instance, which shares its
// content with others.
enum class Visibility {
    inherited, // As visible as their parent.
    invisible,
    visible,    // Also shows the ancestors that hide them at the current time. What else those hid stays hidden.
    only,       // First resets all visibility as ResetVisibility does, and hides everything but these.
    from_files, // Removes what the session says, so that the files decide again.
};
struct SetVisibility {
    static constexpr std::string_view id = "prims.visibility";
    static constexpr Kind kind = Kind::edit;
    pxr::SdfPathVector paths;
    Visibility visibility = Visibility::invisible;
};
// Removes all that the session layer says about the visibility of prims, so that the files decide again.
struct ResetVisibility {
    static constexpr std::string_view id = "prims.reset_visibility";
    static constexpr Kind kind = Kind::edit;
};
// Activates or deactivates prims in the session layer. An inactive prim is not drawn, and has no children on the stage.
// Deactivated prims and those below them are not selected any more, as in usdview. Leaves out the stage's root and prims
// in an instance, and is refused if there are no others.
struct ActivatePrims {
    static constexpr std::string_view id = "prims.activate";
    static constexpr Kind kind = Kind::edit;
    pxr::SdfPathVector paths;
    bool active = true;
};
// Chooses what stands in for models, in the session layer. Leaves out other prims, and is refused if there is no active
// model, or only ones in an instance. The models below take it over, unless they have a mode of their own. By OpenUSD's
// rules, it replaces components and the models that the files choose with model:applyDrawMode.
enum class ModelDrawMode {
    standard, // Nothing: the model itself is drawn.
    cards,
    bounds,
    origin,
    from_files, // Removes what the session says, so that the files decide again.
};
struct SetDrawMode {
    static constexpr std::string_view id = "prims.draw_mode";
    static constexpr Kind kind = Kind::edit;
    pxr::SdfPathVector paths;
    ModelDrawMode mode = ModelDrawMode::standard;
};
// Shows or hides the guides of cameras, in the session layer. Leaves out other prims, and is refused if there is no
// active camera, or only ones in an instance.
struct ShowGuides {
    static constexpr std::string_view id = "prims.guides";
    static constexpr Kind kind = Kind::edit;
    pxr::SdfPathVector paths;
    bool shown = true;
};
// Replaces the selection. An empty list clears it. Expands the ancestors of the selected prims in the prim tree. Always
// clears the selected property. The stage's root can be selected like a prim.
struct SelectPrims {
    static constexpr std::string_view id = "selection.set";
    static constexpr Kind kind = Kind::view_state;
    pxr::SdfPathVector paths;
    // Of these prims, only the instances with these indices are meant, as a point instancer draws them.
    Instances instances = {};
};
// Chooses what a click in the view selects. Stages that are opened later keep it.
struct SetPickMode {
    static constexpr std::string_view id = "pick.mode";
    static constexpr Kind kind = Kind::view_state;
    PickMode mode = PickMode::prims;
};
// Shows or hides information about the prim under the pointer. Stages that are opened later keep it.
struct ShowPrimInfo {
    static constexpr std::string_view id = "pick.info";
    static constexpr Kind kind = Kind::view_state;
    bool shown = true;
};
// Selects a property of the one selected prim, or with an empty name none, so that the prim itself is inspected.
struct SelectProperty {
    static constexpr std::string_view id = "property.select";
    static constexpr Kind kind = Kind::view_state;
    std::string name;
};
// Shows or hides the children of a prim in the prim tree. While searching, this applies to that search only.
struct ExpandPrim {
    static constexpr std::string_view id = "prims.expand";
    static constexpr Kind kind = Kind::view_state;
    pxr::SdfPath path;
    bool expanded = true;
};
// Shows this many levels of children below the stage's root in the prim tree, and collapses all deeper prims. While
// searching, this applies to that search only. Refused if the tree would get more rows than PrimRows::expand_limit.
struct ExpandToDepth {
    static constexpr std::string_view id = "prims.expand_to_depth";
    static constexpr Kind kind = Kind::view_state;
    static constexpr int all = std::numeric_limits<int>::max();
    int depth = 1; // 0 collapses the root too.
};
// Limits the prim tree to the prims whose name, or display name while these are used, contains the text, with their ancestors. An empty text ends the search.
struct SearchPrims {
    static constexpr std::string_view id = "prims.search";
    static constexpr Kind kind = Kind::view_state;
    std::string text; // UTF-8.
};
// Chooses the kinds of prims in the prim tree. Prims that it hides are not selected any more. Stages that are opened
// later show the same kinds.
struct ShowPrimKinds {
    static constexpr std::string_view id = "prims.show";
    static constexpr Kind kind = Kind::view_state;
    PrimKinds kinds;
};
// Whether the prim tree and its search go by the display names of the prims that have one. Lasts for stages that are
// opened later.
struct UseDisplayNames {
    static constexpr std::string_view id = "prims.use_display_names";
    static constexpr Kind kind = Kind::view_state;
    bool on = true;
};
// Chooses the elements to list of the selected property's array. Lasts until another property is selected.
struct SliceValue {
    static constexpr std::string_view id = "value.slice";
    static constexpr Kind kind = Kind::view_state;
    ValueSlice slice;
};
struct SetTime {
    static constexpr std::string_view id = "time.set";
    static constexpr Kind kind = Kind::view_state;
    double time = 0; // In the stage's time codes. May lie outside its range, as in USD.
};
struct SetPlaying {
    static constexpr std::string_view id = "playback.set";
    static constexpr Kind kind = Kind::view_state;
    bool playing = false;
};
// Goes to a later frame, or to an earlier one if negative, of the playback range. Frames follow one another by the stage's
// frame rate, from the start of the range, and the first comes after the last. From between two frames, the first step
// goes to the nearer one in its direction.
struct StepTime {
    static constexpr std::string_view id = "time.step";
    static constexpr Kind kind = Kind::view_state;
    int frames = 1;
};
struct TimeRange {
    double start = 0, end = 0; // In the stage's time codes.
    bool operator==(const TimeRange&) const = default;
};
// Sets what playback repeats, and moves the time into it. The stage's own range makes playback follow the stage again.
struct SetPlaybackRange {
    static constexpr std::string_view id = "playback.range";
    static constexpr Kind kind = Kind::view_state;
    TimeRange range;
};
// Views the stage through a camera prim, at every time. With an empty path, a free camera takes over from the same view.
struct UseCamera {
    static constexpr std::string_view id = "camera.use";
    static constexpr Kind kind = Kind::view_state;
    pxr::SdfPath camera;
};
// Moving a camera prim's view does not move the prim: a free camera takes over from the same view.
struct OrbitCamera {
    static constexpr std::string_view id = "camera.orbit";
    static constexpr Kind kind = Kind::view_state;
    double left = 0, up = 0; // Degrees by which the camera goes around the point it looks at.
};
struct PanCamera {
    static constexpr std::string_view id = "camera.pan";
    static constexpr Kind kind = Kind::view_state;
    double right = 0, up = 0; // In stage units, in the plane of the view.
};
// Scales the distance to the point that the camera looks at or, for an orthographic camera, the size of what it shows.
struct ZoomCamera {
    static constexpr std::string_view id = "camera.zoom";
    static constexpr Kind kind = Kind::view_state;
    double factor = 1; // Less than 1 to see things larger.
};
// Fits the selected prims into the view or, without a selection, the whole stage. Keeps the direction of the view.
struct FrameSelection {
    static constexpr std::string_view id = "camera.frame";
    static constexpr Kind kind = Kind::view_state;
};
// Exchanges the view with the one before the last FrameSelection or ResetCamera, so that doing it twice changes nothing.
// Brings a camera prim or the free camera back with its lens, but no other settings.
struct ToggleFramedView {
    static constexpr std::string_view id = "camera.toggle_framed";
    static constexpr Kind kind = Kind::view_state;
};
// Returns to the view that the stage opened with.
struct ResetCamera {
    static constexpr std::string_view id = "camera.reset";
    static constexpr Kind kind = Kind::view_state;
};
// Sets the field of view. Views that later start or are reset have it too, also of other stages. If a camera prim is in
// use, a free camera takes over from the same view. Refused for an orthographic camera.
struct SetFieldOfView {
    static constexpr std::string_view id = "camera.fov";
    static constexpr Kind kind = Kind::view_state;
    double degrees = default_fov; // From bottom to top.
};
// Chooses the clipping planes of the free camera, which takes over from a camera prim. Stages that are opened later keep
// them.
struct SetClipping {
    static constexpr std::string_view id = "camera.clipping";
    static constexpr Kind kind = Kind::view_state;
    Clipping clipping;
};
// Locks the free camera's aspect ratio or, without one, unlocks it. A free camera takes over from a camera prim. Views
// that later start or are reset have the ratio too, also of other stages; one that takes over from a camera prim locks to
// the prim's instead. Without a mask, locking also shows a full one, so that the ratio can be seen.
struct LockAspect {
    static constexpr std::string_view id = "camera.aspect";
    static constexpr Kind kind = Kind::view_state;
    std::optional<double> ratio; // Width by height.
};
struct ShowCameraGuides {
    static constexpr std::string_view id = "view.camera_guides";
    static constexpr Kind kind = Kind::view_state;
    CameraGuides guides;
};
// How the view shows the stage. Stages that are opened later keep all of these.
struct SetShading {
    static constexpr std::string_view id = "view.shading";
    static constexpr Kind kind = Kind::view_state;
    Shading shading = Shading::smooth;
};
struct SetComplexity {
    static constexpr std::string_view id = "view.complexity";
    static constexpr Kind kind = Kind::view_state;
    Complexity complexity = Complexity::low;
};
// Chooses the prims to draw by their purpose. Framing and bounding boxes also take in only these.
struct ShowPurposes {
    static constexpr std::string_view id = "view.purposes";
    static constexpr Kind kind = Kind::view_state;
    Purposes purposes;
};
struct SetLights {
    static constexpr std::string_view id = "view.lights";
    static constexpr Kind kind = Kind::view_state;
    Lights lights;
};
struct ShowBoundingBoxes {
    static constexpr std::string_view id = "view.boxes";
    static constexpr Kind kind = Kind::view_state;
    BoundingBoxes boxes;
};
struct SetBackground {
    static constexpr std::string_view id = "view.background";
    static constexpr Kind kind = Kind::view_state;
    Background background = Background::dark_grey;
};
struct ShowHeadsUp {
    static constexpr std::string_view id = "view.hud";
    static constexpr Kind kind = Kind::view_state;
    HeadsUp heads_up;
};
// Shows one of the renderer's outputs (AOVs), such as the depth, instead of the color.
struct ShowOutput {
    static constexpr std::string_view id = "view.aov";
    static constexpr Kind kind = Kind::view_state;
    pxr::TfToken output{"color"};
};
// Draws with another renderer. It has settings of its own, which it keeps while others are in use. Shows color if it does
// not have the output that was shown. Stages that are opened later keep the renderer.
struct UseRenderer {
    static constexpr std::string_view id = "renderer.use";
    static constexpr Kind kind = Kind::view_state;
    pxr::TfToken renderer; // The ID of its plugin.
};
// Changes settings that the renderer has, by their keys. Changes all of them or, if the renderer does not accept one,
// none. Stages that are opened later keep them.
struct SetRendererSettings {
    static constexpr std::string_view id = "renderer.settings";
    static constexpr Kind kind = Kind::view_state;
    std::vector<std::pair<pxr::TfToken, SettingValue>> values;
};
// Lets the renderer wait with an image that it is still improving, or go on. Refused if it cannot do that.
struct PauseRenderer {
    static constexpr std::string_view id = "renderer.pause";
    static constexpr Kind kind = Kind::view_state;
    bool paused = true;
};
// Ends the renderer's work on the image, or starts it anew. Refused if it cannot do that.
struct StopRenderer {
    static constexpr std::string_view id = "renderer.stop";
    static constexpr Kind kind = Kind::view_state;
    bool stopped = true;
};
// Turns one of OpenUSD's debug flags on or off, for the whole process. What they print goes to the console.
struct SetDebugFlag {
    static constexpr std::string_view id = "debug.flag";
    static constexpr Kind kind = Kind::view_state;
    std::string name; // Exactly; TF_DEBUG's patterns are not taken.
    bool on = true;
};
using Command =
    std::variant<OpenStage, ReopenStage, ReloadLayers, LoadPrims, SetVariant, SetVisibility, ResetVisibility,
                 ActivatePrims, SetDrawMode, ShowGuides, SelectPrims, SetPickMode, ShowPrimInfo, SelectProperty,
                 ExpandPrim, ExpandToDepth, SearchPrims, ShowPrimKinds, UseDisplayNames, SliceValue, SetTime,
                 SetPlaying, StepTime, SetPlaybackRange, UseCamera, OrbitCamera, PanCamera, ZoomCamera, FrameSelection,
                 ToggleFramedView, ResetCamera, SetFieldOfView, SetClipping, LockAspect, ShowCameraGuides, SetShading,
                 SetComplexity, ShowPurposes, SetLights, ShowBoundingBoxes, SetBackground, ShowHeadsUp, ShowOutput,
                 UseRenderer, SetRendererSettings, PauseRenderer, StopRenderer, SetDebugFlag>;

std::string_view id(const Command&);
Kind kind(const Command&);

// Who asks for a command. The caller states it, so what gives commands from elsewhere must set it itself.
enum class Source { unknown, person, agent, command_line, test };

// What the application lets an agent do. Other sources are people and their own programs, who need no permission.
enum class Permission {
    refuse,
    ask, // Only what a person has approved.
    allow,
};
struct Permissions {
    bool read = false; // Observations, which are no commands.
    Permission view_state = Permission::refuse, edit = Permission::refuse, external_access = Permission::refuse;
    Permission& of(Kind);
    bool operator==(const Permissions&) const = default;
};

struct Request {
    Command command;
    // The revision that the caller based its decision on, if that matters. Refused when the stage has moved on.
    std::optional<Revision> revision = {};
    Source source = Source::unknown;
    bool approved = false; // A person has seen exactly this request of an agent, and agreed.
};

enum class Outcome {
    succeeded,
    failed,  // It ran but could not complete. The state is as before.
    refused, // Nothing ran.
};

struct Result {
    Outcome outcome;
    std::vector<usd::Diagnostic> diagnostics; // Never empty unless it succeeded.
    Revision revision;                        // After the command.
};

// A command that ran or was refused.
struct Executed {
    const Request& request;
    Revision before; // Of the stage, with every change made before the command.
    double time;     // The session's before the command. 0 without a stage.
    const Result& result;
    std::optional<Permission> permission; // Of an agent, for this kind of command.
};

// ---- State -------------------------------------------------------------------------------------------------------

// The application's state: one stage session at a time, changed only by commands and by the passing of time. Knows no
// UI, window or GPU. Use it from one thread, the one that also edits and renders the stage.
class Workbench {
public:
    Result execute(const Request&);
    // Tells about every command from now on, after it, whoever gave it. There is one listener, which must not give
    // commands itself.
    using Listener = std::function<void(const Workbench&, const Executed&)>;
    void report_to(Listener listener) { listener_ = std::move(listener); }

    // What agents may do from now on. At first nothing.
    void grant(const Permissions& permissions) { permissions_ = permissions; }
    const Permissions& permissions() const { return permissions_; }

    // Settles what changed on the stage since the last call into at most one new revision, and forgets selected
    // and expanded prims and a camera prim that no longer exist. Call once in each frame; execute() also does it first.
    void settle();
    // Whether there is nothing to settle, so that the revision describes the stage.
    bool settled() const { return !session_.opened || !session_.opened->changed(); }
    // What settling, or reopening the stage, had to change by itself, for the user to see.
    std::vector<usd::Diagnostic> take_diagnostics() { return std::exchange(diagnostics_, {}); }

    // Moves the time forward while the stage animates, repeating the playback range.
    void advance(double seconds);
    // Whether time passes: the stage plays, and the playback range is not empty.
    bool animating() const;

    Revision revision() const { return revision_; }
    // Null before the first stage is opened. For reading and rendering; people's changes go through commands.
    pxr::UsdStageRefPtr stage() const { return session_.opened ? session_.opened->stage() : nullptr; }
    const pxr::SdfPathVector& selection() const { return session_.selection; } // Without duplicates.
    // Of the selected prims that are not selected as a whole, the instances that are.
    const Instances& selected_instances() const { return session_.instances; }
    PickMode pick_mode() const { return pick_mode_; }
    bool prim_info() const { return prim_info_; } // Whether to show it for the prim under the pointer.
    // The command for a click on what the view shows, or on the background. Nothing if the click changes nothing.
    std::optional<SelectPrims> select_picked(const std::optional<Hit>&, PickGesture) const;
    // The name of the selected property, of the one selected prim. Empty for none.
    const std::string& property() const { return session_.property; }
    // The elements to list of its value, if that is an array.
    const ValueSlice& value_slice() const { return session_.slice; }
    const std::string& search() const { return session_.browsing.search; } // In the prim tree.
    const PrimKinds& prim_kinds() const { return session_.browsing.kinds; }
    bool uses_display_names() const { return session_.browsing.display_names; } // In the prim tree.
    // Whether LoadPrims would accept the selected prims.
    bool selection_loadable() const;
    // Whether ActivatePrims would activate a selected prim, or deactivate one.
    bool selection_can_become(bool active) const;
    // Whether SetVisibility would accept the selected prims.
    bool selection_has_visibility() const;
    // Whether the session layer says something about the visibility of a selected prim, which SetVisibility can remove.
    bool selection_has_session_visibility() const;
    // The rows of the prim tree at the current time. A new object only when they changed. Changes that are not settled
    // yet are left out.
    std::shared_ptr<const PrimRows> prim_rows() const;
    // The properties of the selected prim, without rows unless exactly one is selected, as in usdview. Gives a new object
    // only when that prim, the selection or, for a prim with animated values, the time changed. Call settle() first.
    std::shared_ptr<const PropertyRows> property_rows() const;
    // About the selected property or, without one, the selected prim, and without rows unless exactly one prim is
    // selected. Each is read when it is first asked for, and gives a new object only when that selection or something
    // that it may depend on changed, which for the latter two is anything on the stage. Call settle() first.
    std::shared_ptr<const MetadataRows> metadata_rows() const;
    std::shared_ptr<const LayerRows> layer_rows() const;
    std::shared_ptr<const CompositionRows> composition_rows() const;
    // The value of the selected property at the current time, and nothing without one. Also read when first asked for, and
    // a new object only after a change that can affect it or, if it is animated, of the time. Call settle() first.
    std::shared_ptr<const ValueRows> value_rows() const;
    // The camera prim that the stage is viewed through. Empty for the free camera.
    const pxr::SdfPath& scene_camera() const { return session_.scene_camera; }
    // The camera prims that it can be viewed through. Read when first asked for, which visits the whole stage, and again
    // after prims came or went. Needs a stage. Call settle() first.
    std::shared_ptr<const pxr::SdfPathVector> cameras() const;
    // The one selected prim if UseCamera would accept it, and otherwise empty.
    pxr::SdfPath selected_camera() const;
    // The view at the current time, before it is fitted to a viewport. Needs a stage. Call settle() first.
    pxr::GfCamera camera() const;
    // The aspect ratio of what the camera is to show, if it has one of its own: that of a camera prim, or the one that the
    // free camera is locked to. Also needs a stage.
    std::optional<double> camera_aspect() const;
    // The same, but nothing instead of a view that camera() would first have to choose or measure. To look without having
    // any effect.
    std::optional<pxr::GfCamera> known_camera() const;
    // Whether ToggleFramedView has a view to return to. A camera prim may be gone since.
    bool has_former_view() const;
    // How many stage units a viewport of this aspect ratio shows from bottom to top, at the point the camera looks at.
    // Also needs a stage.
    double view_height(double aspect) const { return free_camera().view_height(aspect); }
    // Around what the stage draws, or a unit sphere if it draws nothing. Measured when first needed, and again only
    // after changes that can matter, but not when only the time changes. Also needs a stage. Call settle() first.
    const Sphere& stage_bounds() const;
    const DisplaySettings& display() const { return display_; }
    // The renderer that commands control. Null without one, which refuses them. It must stay until another replaces it.
    const Renderer* renderer() const { return renderer_; }
    void use(Renderer* renderer) { renderer_ = renderer; }
    // Those to draw around the selected prims at the current time: none without a selection, or while time passes unless
    // the settings say so. Measured again only after a change of the stage, the time, the selection or the purposes. Call
    // settle() first.
    std::vector<pxr::GfBBox3d> selection_boxes() const;
    // What is in the selected prims and below them or, without a selection, in the whole stage, at the current time.
    // Counted when first asked for, which visits all of it, and again only after a change of the stage, the selection
    // or, if the counts depend on it, the time. While time passes, they stay those of an earlier time. Also needs a
    // stage. Call settle() first.
    std::shared_ptr<const SubtreeCounts> subtree_counts() const;
    double time() const { return session_.time; }
    bool playing() const { return session_.playing; }
    // What playback repeats: the stage's own range, unless a command set another. These also need a stage.
    TimeRange playback_range() const;
    double frame_length() const; // The time codes from one frame to the next, above zero.

private:
    using View = std::variant<pxr::SdfPath, FreeCamera>; // Through a camera prim or the free camera.
    struct Session {
        std::unique_ptr<usd::OpenedStage> opened;
        pxr::SdfPathVector selection;
        Instances instances;  // Its keys are in the selection, and have at least one.
        std::string property; // Of the only prim in the selection. Empty for none.
        ValueSlice slice;     // Of its value.
        PrimBrowsing browsing;
        pxr::SdfPath first_camera;       // To return to.
        pxr::SdfPath scene_camera;       // In use, unless empty.
        std::optional<View> former_view; // Before the last framing or reset.
        double time = 0;
        bool playing = false;
        std::optional<TimeRange> range; // Instead of the stage's own.
    };

    Result check_and_run(const Request&, std::optional<Permission>);
    Result run(const OpenStage&);
    Result run(const ReopenStage&);
    Result run(const ReloadLayers&);
    Result run(const LoadPrims&);
    Result run(const SetVariant&);
    Result run(const SetVisibility&);
    Result run(const ResetVisibility&);
    Result run(const ActivatePrims&);
    Result run(const SetDrawMode&);
    Result run(const ShowGuides&);
    Result run(const SelectPrims&);
    Result run(const SetPickMode&);
    Result run(const ShowPrimInfo&);
    Result run(const SelectProperty&);
    Result run(const ExpandPrim&);
    Result run(const ExpandToDepth&);
    Result run(const SearchPrims&);
    Result run(const ShowPrimKinds&);
    Result run(const UseDisplayNames&);
    Result run(const SliceValue&);
    Result run(const SetTime&);
    Result run(const SetPlaying&);
    Result run(const StepTime&);
    Result run(const SetPlaybackRange&);
    Result run(const UseCamera&);
    Result run(const OrbitCamera&);
    Result run(const PanCamera&);
    Result run(const ZoomCamera&);
    Result run(const FrameSelection&);
    Result run(const ToggleFramedView&);
    Result run(const ResetCamera&);
    Result run(const SetFieldOfView&);
    Result run(const SetClipping&);
    Result run(const LockAspect&);
    Result run(const ShowCameraGuides&);
    Result run(const SetShading&);
    Result run(const SetComplexity&);
    Result run(const ShowPurposes&);
    Result run(const SetLights&);
    Result run(const ShowBoundingBoxes&);
    Result run(const SetBackground&);
    Result run(const ShowHeadsUp&);
    Result run(const ShowOutput&);
    Result run(const UseRenderer&);
    Result run(const SetRendererSettings&);
    Result run(const PauseRenderer&);
    Result run(const StopRenderer&);
    Result run(const SetDebugFlag&);
    // Drops what was read from the stage and may differ after the changes.
    void drop_outdated(const usd::StageChanges&);
    // Forgets the prims that no longer exist.
    void forget_missing();
    // Forgets the instances of prims that are not selected any more.
    void forget_instances();
    // Drops what was read about the selection.
    void drop_selected();
    // Selects a property, or none, of the one selected prim.
    void select_property(std::string name);
    // The path of the selected property, or of the only selected prim. Empty without either.
    pxr::SdfPath inspected() const;
    // The end of a command that could not open a stage. Reading files again may have changed the current one.
    Result not_opened(const std::string& path, std::vector<usd::Diagnostic>);
    bool has_prim(const pxr::SdfPath&) const;
    // The free camera in use, or the one that would take over from the camera prim.
    FreeCamera free_camera() const;
    void use(FreeCamera);
    View view() const;
    Result succeeded(std::vector<usd::Diagnostic> = {}) const;
    // Edits those of the prims that `editable` accepts in the session layer, ancestors first, after what `prepare` does.
    // Refused, for the reason, if it accepts none.
    Result edit_prims(const pxr::SdfPathVector&, const std::function<bool(const pxr::UsdPrim&)>& editable,
                      const std::function<bool(pxr::UsdPrim)>& edit, std::string reason,
                      const std::function<bool()>& prepare = {});
    Result refused(std::string reason) const;
    Result failed(std::string reason) const;

    Listener listener_;
    Permissions permissions_;
    Session session_;
    Revision revision_ = 0;
    PickMode pick_mode_ = PickMode::prims;
    bool prim_info_ = false;
    DisplaySettings display_;
    Renderer* renderer_ = nullptr;
    mutable std::shared_ptr<const PrimRows> prim_rows_;         // The last ones. Null before the first.
    mutable bool prim_rows_outdated_ = false;                   // They must be read again.
    mutable double prim_rows_time_ = 0;                         // At which they were last read or compared.
    mutable std::shared_ptr<const PropertyRows> property_rows_; // Null when they must be read again.
    // Likewise. The composition is that of the prim, so it stays when only the selected property changes.
    mutable std::shared_ptr<const ValueRows> value_rows_;
    mutable std::shared_ptr<const MetadataRows> metadata_rows_;
    mutable std::shared_ptr<const LayerRows> layer_rows_;
    mutable std::shared_ptr<const CompositionRows> composition_rows_;
    // Measuring a stage can be slow, so these wait until a view needs them. The bounds are those at the time when they
    // were measured. Without a free camera, the next view frames the stage.
    mutable StageBounds stage_bounds_;
    mutable std::optional<FreeCamera> free_camera_;
    mutable std::shared_ptr<const pxr::SdfPathVector> cameras_; // Null when they must be read again.
    // The boxes of the selection, and what they were measured for.
    struct SelectionBoxes {
        Revision revision;
        double time;
        pxr::SdfPathVector selection;
        Instances instances;
        Purposes purposes;
        std::vector<pxr::GfBBox3d> boxes;
    };
    mutable std::optional<SelectionBoxes> selection_boxes_;
    // The last counts, and what they were counted for.
    struct CountedSubtrees {
        Revision revision;
        pxr::SdfPathVector selection;
        std::shared_ptr<const SubtreeCounts> counts;
    };
    mutable std::optional<CountedSubtrees> subtree_counts_;
    std::vector<usd::Diagnostic> diagnostics_;
};

} // namespace kumiusd::workbench
