#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/debug.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/variantSets.h>
#include <pxr/usd/usdGeom/camera.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/metrics.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdGeom/visibilityAPI.h>
#pragma warning(pop)
#include <algorithm>
#include <cmath>
#include <unordered_set>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

using usd::Diagnostic;

namespace {

constexpr auto no_renderer = "There is no renderer";

bool has_camera(const UsdStageRefPtr& stage, const SdfPath& path) {
    const auto prim = path.IsPrimPath() ? stage->GetPrimAtPath(path) : UsdPrim();
    return prim && prim.IsActive() && UsdGeomCamera(prim);
}

// By usdview's rule.
bool loadable(const UsdPrim& prim) {
    return prim && prim.IsActive() && !prim.IsPrototype() && !prim.IsInPrototype() &&
           (prim.IsGroup() || prim.HasAuthoredPayloads());
}

bool in_instance(const UsdPrim& prim) { return prim.IsInstanceProxy() || prim.IsInPrototype() || prim.IsPrototype(); }

// Whether a property is shown in the prim tree.
bool has_column(const SdfPath& path) {
    if (!path.IsPrimPropertyPath()) return false;
    const auto& name = path.GetNameToken();
    return name == UsdGeomTokens->visibility || name == UsdGeomTokens->guideVisibility ||
           name == UsdGeomTokens->modelDrawMode;
}

TimeRange range_of(const UsdStageRefPtr& stage) { return {stage->GetStartTimeCode(), stage->GetEndTimeCode()}; }

} // namespace

std::string_view id(const Command& command) {
    return std::visit([](const auto& value) { return value.id; }, command);
}

Kind kind(const Command& command) {
    return std::visit([](const auto& value) { return value.kind; }, command);
}

Permission& Permissions::of(Kind kind) {
    switch (kind) {
        case Kind::view_state:
            return view_state;
        case Kind::edit:
            return edit;
        default:
            return external_access;
    }
}

Result Workbench::succeeded(std::vector<Diagnostic> diagnostics) const {
    return {Outcome::succeeded, std::move(diagnostics), revision_};
}

Result Workbench::refused(std::string reason) const {
    return {Outcome::refused, {{Diagnostic::Severity::error, std::move(reason)}}, revision_};
}

Result Workbench::failed(std::string reason) const {
    return {Outcome::failed, {{Diagnostic::Severity::error, std::move(reason)}}, revision_};
}

Result Workbench::execute(const Request& request) {
    settle(); // So that the revision covers every change made before the command.
    const auto before = revision_;
    const auto time = session_.time;
    const auto permission = request.source == Source::agent
                                ? std::optional(permissions_.of(workbench::kind(request.command)))
                                : std::nullopt;
    auto result = check_and_run(request, permission);
    if (listener_) listener_(*this, {request, before, time, result, permission});
    return result;
}

Result Workbench::check_and_run(const Request& request, std::optional<Permission> permission) {
    if (permission == Permission::refuse) return refused("The application does not let agents do this");
    if (permission == Permission::ask && !request.approved) return refused("Nobody has approved this");
    if (request.revision && *request.revision != revision_)
        return refused("The request is based on revision " + std::to_string(*request.revision) +
                       ", but the stage is at revision " + std::to_string(revision_));
    // A debug flag can tell why a stage does not open.
    if (!session_.opened && !std::holds_alternative<OpenStage>(request.command) &&
        !std::holds_alternative<SetDebugFlag>(request.command))
        return refused("No stage is open");
    return std::visit([this](const auto& command) { return run(command); }, request.command);
}

Result Workbench::run(const OpenStage& command) {
    if (command.path.empty()) return refused("The path of the stage is empty");
    usd::WorkingSet working_set;
    if (!command.payloads) working_set.payloads = UsdStageLoadRules::LoadNone();
    for (const auto& path : command.mask)
        if (!path.IsAbsolutePath() || !path.IsAbsoluteRootOrPrimPath())
            return refused("<" + path.GetString() + "> in the population mask is not the path of a prim");
    if (!command.mask.empty()) working_set.mask = UsdStagePopulationMask(command.mask);
    std::vector<Diagnostic> diagnostics;
    auto opened = usd::OpenedStage::open(command.path, diagnostics, working_set);
    if (!opened) return not_opened(command.path, std::move(diagnostics));
    for (const auto& path : command.mask)
        if (!opened->stage()->GetPrimAtPath(path))
            diagnostics.push_back({Diagnostic::Severity::warning,
                                   "The stage has no prim at <" + path.GetString() + "> in the population mask"});
    if (!command.camera.IsEmpty() && !has_camera(opened->stage(), command.camera)) {
        diagnostics.push_back(
            {Diagnostic::Severity::error, "The stage has no camera at <" + command.camera.GetString() + ">"});
        return not_opened(command.path, std::move(diagnostics));
    }
    const auto start = opened->stage()->GetStartTimeCode();
    const auto kinds = session_.browsing.kinds; // How a person looks at any stage.
    session_ = {
        .opened = std::move(opened), .first_camera = command.camera, .scene_camera = command.camera, .time = start};
    session_.browsing.kinds = kinds;
    ++revision_;
    prim_rows_.reset(); // Even if the other stage has the same ones.
    drop_selected();
    cameras_.reset();
    stage_bounds_.reset();
    free_camera_.reset();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const ReopenStage&) {
    const auto path = stage()->GetRootLayer()->GetIdentifier();
    std::vector<Diagnostic> diagnostics;
    auto opened = usd::OpenedStage::open(path, diagnostics, session_.opened->working_set());
    if (!opened) return not_opened(path, std::move(diagnostics));
    session_.opened = std::move(opened);
    ++revision_;
    drop_outdated({.resynced = {SdfPath::AbsoluteRootPath()}});
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const ReloadLayers&) {
    std::vector<Diagnostic> diagnostics;
    session_.opened->reload(diagnostics);
    settle();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const LoadPrims& command) {
    SdfPathSet paths;
    for (const auto& path : command.paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        if (loadable(stage()->GetPrimAtPath(path))) paths.insert(path);
    }
    if (paths.empty()) return refused("No prim to load or unload is active and has a payload or is a model group");
    std::vector<Diagnostic> diagnostics;
    session_.opened->set_loaded(paths, command.loaded, diagnostics);
    settle();
    return succeeded(std::move(diagnostics));
}

Result Workbench::run(const SetVariant& command) {
    const auto name = "<" + command.prim.GetString() + ">";
    if (!has_prim(command.prim)) return refused("The stage has no prim at " + name);
    const auto prim = stage()->GetPrimAtPath(command.prim);
    if (in_instance(prim)) return refused(name + " is in an instance, so it cannot be edited");
    const auto sets = prim.GetVariantSets();
    if (!sets.HasVariantSet(command.variant_set))
        return refused(name + " has no variant set \"" + command.variant_set + "\"");
    const auto set = sets.GetVariantSet(command.variant_set);
    if (!command.variant.empty()) {
        const auto variants = set.GetVariantNames();
        if (std::ranges::find(variants, command.variant) == variants.end())
            return refused("The variant set \"" + command.variant_set + "\" of " + name + " has no variant \"" +
                           command.variant + "\"");
        if (set.GetVariantSelection() == command.variant) return succeeded();
    }
    std::vector<Diagnostic> diagnostics;
    if (!session_.opened->select_variant(command.prim, command.variant_set, command.variant, diagnostics)) {
        diagnostics.push_back({Diagnostic::Severity::error, "Cannot select a variant of " + name});
        return {Outcome::failed, std::move(diagnostics), revision_};
    }
    settle();
    return succeeded(std::move(diagnostics));
}

Result Workbench::edit_prims(const SdfPathVector& paths, const std::function<bool(const UsdPrim&)>& editable,
                             const std::function<bool(UsdPrim)>& edit, std::string reason) {
    SdfPathSet accepted;
    for (const auto& path : paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        const auto prim = stage()->GetPrimAtPath(path);
        if (prim.IsActive() && !in_instance(prim) && editable(prim)) accepted.insert(path);
    }
    if (accepted.empty()) return refused(std::move(reason));
    std::vector<Diagnostic> diagnostics;
    const auto edit_all = [&] {
        bool done = true;
        for (const auto& path : accepted) done = edit(stage()->GetPrimAtPath(path)) && done;
        return done;
    };
    const bool done = session_.opened->edit_session(edit_all, diagnostics);
    settle();
    if (done) return succeeded(std::move(diagnostics));
    diagnostics.push_back({Diagnostic::Severity::error, "Cannot edit all of the prims"});
    return {Outcome::failed, std::move(diagnostics), revision_};
}

Result Workbench::run(const SetVisibility& command) {
    const auto edit = [&](UsdPrim prim) {
        const auto attribute = UsdGeomImageable(prim).GetVisibilityAttr();
        if (command.visibility == Visibility::from_files)
            return !stage()->GetSessionLayer()->GetAttributeAtPath(attribute.GetPath()) ||
                   prim.RemoveProperty(UsdGeomTokens->visibility);
        const auto& wanted =
            command.visibility == Visibility::invisible ? UsdGeomTokens->invisible : UsdGeomTokens->inherited;
        TfToken now;
        if (!attribute.ValueMightBeTimeVarying() && attribute.Get(&now) && now == wanted) return true;
        return attribute.Set(wanted);
    };
    return edit_prims(
        command.paths, [](const UsdPrim& prim) { return bool(UsdGeomImageable(prim)); }, edit,
        "No prim to show or hide is active, imageable and outside of instances");
}

Result Workbench::run(const ShowGuides& command) {
    const auto edit = [&](UsdPrim prim) {
        // Applying it again would only make OpenUSD compose the prim anew.
        const auto api =
            prim.HasAPI<UsdGeomVisibilityAPI>() ? UsdGeomVisibilityAPI(prim) : UsdGeomVisibilityAPI::Apply(prim);
        return api &&
               api.CreateGuideVisibilityAttr().Set(command.shown ? UsdGeomTokens->visible : UsdGeomTokens->invisible);
    };
    return edit_prims(
        command.paths, [](const UsdPrim& prim) { return prim.IsA<UsdGeomCamera>(); }, edit,
        "No prim to show or hide the guides of is an active camera outside of instances");
}

Result Workbench::not_opened(const std::string& path, std::vector<Diagnostic> diagnostics) {
    settle();
    diagnostics.push_back({Diagnostic::Severity::error, "Cannot open the stage " + path});
    return {Outcome::failed, std::move(diagnostics), revision_};
}

Result Workbench::run(const SelectPrims& command) {
    SdfPathVector selection;
    for (const auto& path : command.paths) {
        if (!has_prim(path)) return refused("The stage has no prim at <" + path.GetString() + ">");
        if (std::find(selection.begin(), selection.end(), path) == selection.end()) selection.push_back(path);
    }
    for (const auto& [path, indices] : command.instances) {
        if (std::ranges::find(selection, path) == selection.end())
            return refused("Instances of <" + path.GetString() + "> are to be selected, but not the prim");
        if (indices.empty() || *indices.begin() < 0)
            return refused("The instances of <" + path.GetString() + "> have no valid index");
    }
    if (selection != session_.selection) drop_selected();
    if (!session_.property.empty()) select_property({});
    session_.selection = std::move(selection);
    session_.instances = command.instances;
    bool revealed = false;
    for (const auto& path : session_.selection)
        for (auto parent = path.GetParentPath(); parent.IsAbsoluteRootOrPrimPath(); parent = parent.GetParentPath())
            revealed |= session_.browsing.expanded.insert(parent).second;
    // A search shows its own rows, and does not need to visit the stage again for this.
    if (revealed && session_.browsing.search.empty()) prim_rows_outdated_ = true;
    return succeeded();
}

std::optional<SelectPrims> Workbench::select_picked(const std::optional<Hit>& hit, PickGesture gesture) const {
    const auto picked = hit ? pick(stage(), *hit, pick_mode_) : std::nullopt;
    if (!picked) return gesture == PickGesture::replace ? std::optional(SelectPrims{}) : std::nullopt;
    const auto& [path, instance] = *picked;
    SelectPrims next;
    if (gesture != PickGesture::replace) next = {session_.selection, session_.instances};
    const auto found = std::ranges::find(next.paths, path);
    const auto of_prim = next.instances.find(path);
    const bool some = of_prim != next.instances.end();
    if (found == next.paths.end()) {
        next.paths.push_back(path);
        if (instance) next.instances[path] = {*instance};
    } else if (gesture == PickGesture::add || instance.has_value() != some) {
        // As in usdview, one instance takes the place of the whole prim, and the whole prim that of its instances.
        if (instance)
            next.instances[path].insert(*instance);
        else
            next.instances.erase(path);
    } else {
        // Toggles one of the instances, or deselects the prim. The last instance takes the prim along.
        if (instance && of_prim->second.erase(*instance) == 0) of_prim->second.insert(*instance);
        if (!instance || of_prim->second.empty()) {
            next.instances.erase(path);
            next.paths.erase(found);
        }
    }
    return next;
}

Result Workbench::run(const SetPickMode& command) {
    pick_mode_ = command.mode;
    return succeeded();
}

Result Workbench::run(const ShowPrimInfo& command) {
    prim_info_ = command.shown;
    return succeeded();
}

Result Workbench::run(const SelectProperty& command) {
    if (command.name == session_.property) return succeeded();
    if (!command.name.empty()) {
        if (session_.selection.size() != 1)
            return refused("A property can only be selected while one prim is selected");
        const auto& path = session_.selection.front();
        if (!SdfPath::IsValidNamespacedIdentifier(command.name) ||
            !stage()->GetPrimAtPath(path).HasProperty(TfToken(command.name)))
            return refused("<" + path.GetString() + "> has no property \"" + command.name + "\"");
    }
    select_property(command.name);
    return succeeded();
}

void Workbench::select_property(std::string name) {
    session_.property = std::move(name);
    session_.slice = {};
    value_rows_.reset();
    metadata_rows_.reset();
    layer_rows_.reset();
}

Result Workbench::run(const SliceValue& command) {
    if (session_.property.empty()) return refused("No property is selected, so there is no value to slice");
    if (command.slice.step == 0) return refused("The step of a slice must not be zero");
    if (command.slice == session_.slice) return succeeded();
    session_.slice = command.slice;
    value_rows_.reset();
    return succeeded();
}

Result Workbench::run(const ShowPrimKinds& command) {
    auto& browsing = session_.browsing;
    if (command.kinds == browsing.kinds) return succeeded();
    browsing.kinds = command.kinds;
    prim_rows_outdated_ = true;
    const auto hidden = std::erase_if(
        session_.selection, [&](const SdfPath& path) { return !shows(command.kinds, stage()->GetPrimAtPath(path)); });
    if (hidden == 0) return succeeded();
    forget_instances();
    select_property({});
    drop_selected();
    return succeeded();
}

Result Workbench::run(const ExpandPrim& command) {
    if (!has_prim(command.path)) return refused("The stage has no prim at <" + command.path.GetString() + ">");
    auto& browsing = session_.browsing;
    const bool searching = !browsing.search.empty();
    auto& paths = searching ? browsing.collapsed : browsing.expanded;
    const bool listed = command.expanded != searching;
    if (listed ? paths.insert(command.path).second : paths.erase(command.path) > 0) prim_rows_outdated_ = true;
    return succeeded();
}

Result Workbench::run(const SearchPrims& command) {
    auto& browsing = session_.browsing;
    if (command.text == browsing.search) return succeeded();
    browsing.search = command.text;
    browsing.collapsed.clear();
    prim_rows_outdated_ = true;
    return succeeded();
}

Result Workbench::run(const SetTime& command) {
    if (!std::isfinite(command.time)) return refused("The time is not a finite number");
    session_.time = command.time;
    return succeeded();
}

Result Workbench::run(const SetPlaying& command) {
    session_.playing = command.playing;
    return succeeded();
}

Result Workbench::run(const StepTime& command) {
    const auto range = playback_range();
    if (range.end <= range.start) return refused("The playback range is empty, so it has no frames to step through");
    if (command.frames == 0) return succeeded();
    // The positions count frames from the start of the range. A time that differs from a frame by rounding only is on it.
    constexpr double rounding = 1e-6;
    const auto length = frame_length();
    const auto count = std::floor((range.end - range.start) / length + rounding) + 1;
    const auto position = (session_.time - range.start) / length;
    const auto from = command.frames > 0 ? std::clamp(std::floor(position + rounding), -1., count - 1)
                                         : std::clamp(std::ceil(position - rounding), 0., count);
    const auto to = std::fmod(from + command.frames, count);
    session_.time = range.start + (to < 0 ? to + count : to) * length;
    return succeeded();
}

Result Workbench::run(const SetPlaybackRange& command) {
    const auto& range = command.range;
    if (!std::isfinite(range.start) || !std::isfinite(range.end))
        return refused("An end of the playback range is not a finite number");
    if (range.start > range.end) return refused("The playback range starts after its end");
    session_.range.reset();
    if (range != range_of(stage())) session_.range = range;
    session_.time = std::clamp(session_.time, range.start, range.end);
    return succeeded();
}

Result Workbench::run(const UseCamera& command) {
    if (command.camera.IsEmpty()) {
        use(free_camera());
        return succeeded();
    }
    if (!has_camera(stage(), command.camera))
        return refused("The stage has no camera at <" + command.camera.GetString() + ">");
    session_.scene_camera = command.camera;
    return succeeded();
}

Result Workbench::run(const OrbitCamera& command) {
    if (!std::isfinite(command.left) || !std::isfinite(command.up)) return refused("An angle is not a finite number");
    auto camera = free_camera();
    camera.orbit(command.left, command.up);
    use(std::move(camera));
    return succeeded();
}

Result Workbench::run(const PanCamera& command) {
    if (!std::isfinite(command.right) || !std::isfinite(command.up))
        return refused("A distance is not a finite number");
    auto camera = free_camera();
    camera.pan(command.right, command.up);
    use(std::move(camera));
    return succeeded();
}

Result Workbench::run(const ZoomCamera& command) {
    if (!std::isfinite(command.factor) || command.factor <= 0)
        return refused("The zoom factor is not a finite number above zero");
    auto camera = free_camera();
    camera.zoom(command.factor, stage_bounds());
    use(std::move(camera));
    return succeeded();
}

Result Workbench::run(const FrameSelection&) {
    const auto& selection = session_.selection;
    const auto sphere = selection.empty()
                            ? stage_bounds()
                            : bounds(stage(), selection, session_.time, display_.purposes, session_.instances);
    if (!sphere) return refused("The selected prims draw nothing that could be framed");
    session_.former_view = view();
    auto camera = free_camera();
    camera.frame(*sphere);
    use(std::move(camera));
    return succeeded();
}

Result Workbench::run(const ToggleFramedView&) {
    if (!has_former_view()) return refused("There is no view from before a framing or a reset to return to");
    auto former = *std::exchange(session_.former_view, view());
    if (const auto* camera = std::get_if<SdfPath>(&former)) {
        session_.scene_camera = *camera;
        return succeeded();
    }
    auto& camera = std::get<FreeCamera>(former);
    if (display_.aspect) camera.set_aspect(*display_.aspect); // It may have been locked since.
    free_camera_ = std::move(camera);
    session_.scene_camera = {};
    return succeeded();
}

Result Workbench::run(const ResetCamera&) {
    session_.former_view = view();
    session_.scene_camera = has_camera(stage(), session_.first_camera) ? session_.first_camera : SdfPath();
    stage_bounds_.reset(); // The stage may have moved on since.
    free_camera_.reset();
    return succeeded();
}

Result Workbench::run(const SetFieldOfView& command) {
    if (!(command.degrees >= least_fov && command.degrees <= greatest_fov))
        return refused("The field of view is not between 0.1 and 179 degrees");
    auto camera = free_camera();
    if (!camera.set_fov(command.degrees)) return refused("An orthographic camera has no field of view");
    use(std::move(camera));
    display_.fov = command.degrees;
    return succeeded();
}

Result Workbench::run(const SetClipping& command) {
    const auto& [automatic, near_plane, far_plane] = command.clipping;
    for (const auto& plane : {near_plane, far_plane})
        if (plane && !(*plane >= nearest_plane && *plane <= farthest_plane))
            return refused("The distance of a clipping plane is not between 0.000001 and 1,000,000,000,000");
    if (near_plane && far_plane && !(float(*near_plane) < float(*far_plane))) // As a camera has them.
        return refused("The near clipping plane is not nearer than the far one");
    use(free_camera());
    display_.clipping = command.clipping;
    return succeeded();
}

Result Workbench::run(const LockAspect& command) {
    if (command.ratio && !(*command.ratio >= least_aspect && *command.ratio <= greatest_aspect))
        return refused("The aspect ratio is not between 0.01 and 100");
    auto camera = free_camera();
    if (command.ratio) camera.set_aspect(*command.ratio);
    use(std::move(camera));
    display_.aspect = command.ratio;
    if (command.ratio && display_.guides.mask == CameraMask::none) display_.guides.mask = CameraMask::full;
    return succeeded();
}

Result Workbench::run(const ShowCameraGuides& command) {
    display_.guides = command.guides;
    return succeeded();
}

Result Workbench::run(const SetShading& command) {
    display_.shading = command.shading;
    return succeeded();
}

Result Workbench::run(const SetComplexity& command) {
    display_.complexity = command.complexity;
    return succeeded();
}

Result Workbench::run(const ShowPurposes& command) {
    if (command.purposes == display_.purposes) return succeeded();
    // What comes into view does not move the camera, even if nothing has asked for the view yet.
    if (session_.scene_camera.IsEmpty()) (void)free_camera();
    display_.purposes = command.purposes;
    stage_bounds_.reset();
    return succeeded();
}

Result Workbench::run(const SetLights& command) {
    display_.lights = command.lights;
    return succeeded();
}

Result Workbench::run(const ShowBoundingBoxes& command) {
    display_.boxes = command.boxes;
    return succeeded();
}

Result Workbench::run(const SetBackground& command) {
    display_.background = command.background;
    return succeeded();
}

Result Workbench::run(const ShowHeadsUp& command) {
    display_.heads_up = command.heads_up;
    return succeeded();
}

Result Workbench::run(const ShowOutput& command) {
    if (!renderer_) return refused(no_renderer);
    const auto outputs = renderer_->outputs();
    if (std::ranges::find(outputs, command.output) == outputs.end())
        return refused("The renderer has no output " + command.output.GetString());
    display_.output = command.output;
    return succeeded();
}

Result Workbench::run(const UseRenderer& command) {
    if (!renderer_) return refused(no_renderer);
    if (command.renderer == renderer_->id()) return succeeded();
    const auto choices = renderer_->choices();
    if (std::ranges::find(choices, command.renderer, &RendererChoice::id) == choices.end())
        return refused("There is no renderer with the ID " + command.renderer.GetString());
    if (auto problem = renderer_->switch_to(command.renderer)) return failed(*std::move(problem));
    const auto outputs = renderer_->outputs();
    if (std::ranges::find(outputs, display_.output) == outputs.end()) display_.output = ShowOutput{}.output;
    return succeeded();
}

Result Workbench::run(const SetRendererSettings& command) {
    if (!renderer_) return refused(no_renderer);
    const auto settings = renderer_->settings();
    const auto find = [&](const TfToken& key) { return std::ranges::find(settings, key, &RendererSetting::key); };
    for (const auto& [key, value] : command.values) {
        const auto setting = find(key);
        if (setting == settings.end()) return refused("The renderer has no setting " + key.GetString());
        if (setting->value.index() != value.index())
            return refused("The renderer's setting " + key.GetString() + " has another type");
        const auto* number = std::get_if<float>(&value);
        if (number && !std::isfinite(*number))
            return refused("The renderer's setting " + key.GetString() + " needs a finite number");
    }
    for (std::size_t i = 0; i < command.values.size(); ++i) {
        const auto& [key, value] = command.values[i];
        if (renderer_->set(key, value)) continue;
        for (std::size_t changed = 0; changed <= i; ++changed) {
            const auto& former = *find(command.values[changed].first);
            renderer_->set(former.key, former.value);
        }
        return failed("The renderer does not accept this value for " + find(key)->name);
    }
    return succeeded();
}

Result Workbench::run(const PauseRenderer& command) {
    if (!renderer_) return refused(no_renderer);
    if (!renderer_->can_pause()) return refused("The renderer cannot be paused");
    if (command.paused == renderer_->paused() || renderer_->pause(command.paused)) return succeeded();
    return failed(command.paused ? "The renderer did not pause" : "The renderer did not go on");
}

Result Workbench::run(const StopRenderer& command) {
    if (!renderer_) return refused(no_renderer);
    if (!renderer_->can_stop()) return refused("The renderer cannot be stopped");
    if (command.stopped == renderer_->stopped() || renderer_->stop(command.stopped)) return succeeded();
    return failed(command.stopped ? "The renderer did not stop" : "The renderer did not start again");
}

Result Workbench::run(const SetDebugFlag& command) {
    // OpenUSD would take a name that ends with * for a pattern.
    const auto names = TfDebug::GetDebugSymbolNames();
    if (std::ranges::find(names, command.name) == names.end())
        return refused("OpenUSD has no debug flag " + one_line(command.name));
    TfDebug::SetDebugSymbolsByName(command.name, command.on);
    return succeeded();
}

void Workbench::settle() {
    if (!session_.opened) return;
    const auto changes = session_.opened->take_changes();
    if (!changes) return;
    ++revision_;
    drop_outdated(*changes);
}

// What a notice says about each kind of change was checked in OpenUSD 26.08. Whatever can add, remove or reorder prims,
// or change their type or whether they are active, resyncs them. A change to what instances share is also told by its
// path in their prototype, but not by the paths of their proxies.
void Workbench::drop_outdated(const usd::StageChanges& changes) {
    const auto shared = [](const SdfPath& path) { return UsdPrim::IsPathInPrototype(path); };
    const auto resyncs_prim = [](const SdfPath& path) { return path.IsAbsoluteRootOrPrimPath(); };

    if (std::ranges::any_of(changes.resynced, resyncs_prim)) {
        forget_missing();
        cameras_.reset();
        // A prim has a row only if its parent has one or is the root. Its coming or going can also change that parent's.
        std::unordered_set<SdfPath, SdfPath::Hash> parents;
        for (const auto& path : changes.resynced) {
            if (!resyncs_prim(path)) continue;
            prim_rows_outdated_ |= path.IsAbsoluteRootPath() || path.IsRootPrimPath() || shared(path);
            parents.insert(path.GetParentPath());
        }
        // Any instance can bring a prototype or take it along.
        prim_rows_outdated_ =
            prim_rows_outdated_ || session_.browsing.kinds.prototypes || !session_.browsing.search.empty() ||
            !prim_rows_ ||
            std::ranges::any_of(prim_rows_->rows, [&](const PrimRow& row) { return parents.contains(row.path); });
    }

    prim_rows_outdated_ = prim_rows_outdated_ || std::ranges::any_of(changes.resynced, has_column) ||
                          std::ranges::any_of(changes.changed, has_column);
    // Changes of the root can place animated values at other times.
    if (prim_rows_ && prim_rows_->animated &&
        std::ranges::find(changes.changed, SdfPath::AbsoluteRootPath()) != changes.changed.end())
        prim_rows_outdated_ = true;

    if (session_.selection.size() == 1) {
        const auto& prim = session_.selection.front();
        const auto of_prim = [&](const SdfPath& path) { return path.GetPrimPath() == prim || shared(path); };
        const auto around_prim = [&](const SdfPath& path) { return prim.HasPrefix(path) || of_prim(path); };
        if (std::ranges::any_of(changes.resynced, around_prim) || std::ranges::any_of(changes.changed, of_prim) ||
            std::ranges::any_of(changes.assets, around_prim))
            drop_selected();
        // A layer that is muted or becomes a sublayer is in the list of every prim, but the notice only names those that
        // it has an opinion about.
        layer_rows_.reset();
        composition_rows_.reset();
        if (!session_.property.empty() && !stage()->GetPrimAtPath(prim).HasProperty(TfToken(session_.property))) {
            diagnostics_.push_back(
                {Diagnostic::Severity::warning, "<" + prim.GetString() + "." + session_.property +
                                                    "> is no longer selected, because it no longer exists"});
            select_property({});
        }
        // The curve of a spline covers the stage's time range.
        if (std::ranges::any_of(changes.changed, [](const SdfPath& path) { return path.IsAbsoluteRootPath(); }))
            value_rows_.reset();
    }

    stage_bounds_.change(stage(), changes);
}

void Workbench::forget_missing() {
    if (!session_.scene_camera.IsEmpty() && !has_camera(stage(), session_.scene_camera)) {
        diagnostics_.push_back({Diagnostic::Severity::warning, "The camera at <" + session_.scene_camera.GetString() +
                                                                   "> no longer exists, so a free camera replaces it"});
        session_.scene_camera = {};
    }
    const auto gone = [this](const SdfPath& path) { return !has_prim(path); };
    std::erase_if(session_.browsing.expanded, gone);
    std::erase_if(session_.browsing.collapsed, gone);
    const auto selected = std::erase_if(session_.selection, [this](const SdfPath& path) {
        if (has_prim(path)) return false;
        diagnostics_.push_back({Diagnostic::Severity::warning,
                                "<" + path.GetString() + "> is no longer selected, because it no longer exists"});
        return true;
    });
    if (selected == 0) return;
    forget_instances();
    drop_selected(); // Another number of selected prims can remain.
    select_property({});
}

void Workbench::forget_instances() {
    std::erase_if(session_.instances, [this](const auto& of_prim) {
        return std::ranges::find(session_.selection, of_prim.first) == session_.selection.end();
    });
}

void Workbench::drop_selected() {
    property_rows_.reset();
    value_rows_.reset();
    metadata_rows_.reset();
    layer_rows_.reset();
    composition_rows_.reset();
}

bool Workbench::has_prim(const SdfPath& path) const {
    return path.IsAbsoluteRootOrPrimPath() && stage()->GetPrimAtPath(path);
}

bool Workbench::selection_loadable() const {
    return std::ranges::any_of(session_.selection,
                               [this](const SdfPath& path) { return loadable(stage()->GetPrimAtPath(path)); });
}

bool Workbench::selection_has_session_visibility() const {
    return std::ranges::any_of(session_.selection, [this](const SdfPath& path) {
        return path.IsPrimPath() &&
               stage()->GetSessionLayer()->GetAttributeAtPath(path.AppendProperty(UsdGeomTokens->visibility));
    });
}

const Sphere& Workbench::stage_bounds() const {
    return stage_bounds_.measure(stage(), session_.time, display_.purposes);
}

FreeCamera Workbench::free_camera() const {
    const bool z_up = UsdGeomGetStageUpAxis(stage()) == UsdGeomTokens->z;
    if (!session_.scene_camera.IsEmpty()) return FreeCamera(camera(), z_up, stage_bounds());
    if (!free_camera_) free_camera_.emplace(z_up, stage_bounds(), display_.fov, display_.aspect.value_or(1));
    return *free_camera_;
}

Workbench::View Workbench::view() const {
    if (!session_.scene_camera.IsEmpty()) return session_.scene_camera;
    return free_camera();
}

bool Workbench::has_former_view() const {
    if (!session_.former_view) return false;
    const auto* camera = std::get_if<SdfPath>(&*session_.former_view);
    return !camera || has_camera(stage(), *camera);
}

void Workbench::use(FreeCamera camera) {
    if (!session_.scene_camera.IsEmpty() && display_.aspect) display_.aspect = camera.aspect(); // The view stays.
    free_camera_ = std::move(camera);
    session_.scene_camera = {};
}

GfCamera Workbench::camera() const {
    if (!session_.scene_camera.IsEmpty())
        return UsdGeomCamera(stage()->GetPrimAtPath(session_.scene_camera)).GetCamera(session_.time);
    return free_camera().view(stage_bounds(), display_.clipping);
}

std::optional<double> Workbench::camera_aspect() const {
    if (session_.scene_camera.IsEmpty()) return display_.aspect;
    const double ratio = camera().GetAspectRatio();
    return ratio > 0 && std::isfinite(ratio) ? std::optional(ratio) : std::nullopt;
}

std::optional<GfCamera> Workbench::known_camera() const {
    if (!stage()) return std::nullopt;
    if (!session_.scene_camera.IsEmpty()) return camera();
    const auto* bounds = stage_bounds_.known();
    return free_camera_ && bounds ? std::optional(free_camera_->view(*bounds, display_.clipping)) : std::nullopt;
}

std::shared_ptr<const SdfPathVector> Workbench::cameras() const {
    if (!cameras_) cameras_ = std::make_shared<const SdfPathVector>(find_cameras(stage()));
    return cameras_;
}

SdfPath Workbench::selected_camera() const {
    if (session_.selection.size() != 1 || !has_camera(stage(), session_.selection.front())) return {};
    return session_.selection.front();
}

std::vector<GfBBox3d> Workbench::selection_boxes() const {
    const auto& [shown, aligned, oriented, during_playback] = display_.boxes;
    if (!shown || !(aligned || oriented) || session_.selection.empty() || (animating() && !during_playback)) return {};
    if (!selection_boxes_ || selection_boxes_->revision != revision_ || selection_boxes_->time != session_.time ||
        selection_boxes_->selection != session_.selection || selection_boxes_->instances != session_.instances ||
        selection_boxes_->purposes != display_.purposes)
        selection_boxes_ = {revision_,
                            session_.time,
                            session_.selection,
                            session_.instances,
                            display_.purposes,
                            boxes(stage(), session_.selection, session_.time, display_.purposes, session_.instances)};
    auto result = selection_boxes_->boxes;
    if (!result.empty() && !oriented) result.pop_back();
    if (!result.empty() && !aligned) result.erase(result.begin());
    return result;
}

std::shared_ptr<const SubtreeCounts> Workbench::subtree_counts() const {
    const auto& last = subtree_counts_;
    const bool same = last && last->revision == revision_ && last->selection == session_.selection;
    if (!same || (last->counts->animated && last->counts->time != session_.time && !animating())) {
        const auto& selection = session_.selection;
        const auto roots = selection.empty() ? SdfPathVector{SdfPath::AbsoluteRootPath()} : selection;
        subtree_counts_ = {revision_, selection,
                           std::make_shared<const SubtreeCounts>(count_subtrees(stage(), roots, session_.time))};
    }
    return subtree_counts_->counts;
}

std::shared_ptr<const PrimRows> Workbench::prim_rows() const {
    if (prim_rows_ && !prim_rows_outdated_) {
        if (std::exchange(prim_rows_time_, session_.time) != session_.time)
            if (auto rows = at_time(*prim_rows_, stage(), session_.time))
                prim_rows_ = std::make_shared<const PrimRows>(*std::move(rows));
        return prim_rows_;
    }
    auto read = read_prim_rows(stage(), session_.browsing, session_.time, revision_);
    prim_rows_outdated_ = false;
    prim_rows_time_ = session_.time;
    // Whoever has the same rows already need not take them in again.
    if (!prim_rows_ || read != *prim_rows_) prim_rows_ = std::make_shared<const PrimRows>(std::move(read));
    return prim_rows_;
}

std::shared_ptr<const PropertyRows> Workbench::property_rows() const {
    const auto& selection = session_.selection;
    if (!property_rows_)
        property_rows_ = std::make_shared<const PropertyRows>(read_property_rows(
            stage(), selection.size() == 1 ? selection.front() : SdfPath(), session_.time, revision_));
    else if (property_rows_->time != session_.time && animated(*property_rows_))
        property_rows_ = std::make_shared<const PropertyRows>(at_time(*property_rows_, stage(), session_.time));
    return property_rows_;
}

SdfPath Workbench::inspected() const {
    if (session_.selection.size() != 1) return {};
    const auto& prim = session_.selection.front();
    return session_.property.empty() ? prim : prim.AppendProperty(TfToken(session_.property));
}

std::shared_ptr<const ValueRows> Workbench::value_rows() const {
    if (!value_rows_ || (value_rows_->animated && value_rows_->time != session_.time))
        value_rows_ = std::make_shared<const ValueRows>(read_value_rows(
            stage(), session_.property.empty() ? SdfPath() : inspected(), session_.slice, session_.time, revision_));
    return value_rows_;
}

std::shared_ptr<const MetadataRows> Workbench::metadata_rows() const {
    if (!metadata_rows_)
        metadata_rows_ = std::make_shared<const MetadataRows>(read_metadata_rows(stage(), inspected(), revision_));
    return metadata_rows_;
}

std::shared_ptr<const LayerRows> Workbench::layer_rows() const {
    if (!layer_rows_ || (layer_rows_->animated && layer_rows_->time != session_.time))
        layer_rows_ =
            std::make_shared<const LayerRows>(read_layer_rows(stage(), inspected(), session_.time, revision_));
    return layer_rows_;
}

std::shared_ptr<const CompositionRows> Workbench::composition_rows() const {
    if (!composition_rows_)
        composition_rows_ =
            std::make_shared<const CompositionRows>(read_composition_rows(stage(), inspected(), revision_));
    return composition_rows_;
}

TimeRange Workbench::playback_range() const { return session_.range.value_or(range_of(stage())); }

double Workbench::frame_length() const {
    // usdview also takes 24 for a frame rate below one.
    const auto rate = stage()->GetFramesPerSecond();
    const auto length = stage()->GetTimeCodesPerSecond() / (rate >= 1 ? rate : 24);
    return std::isfinite(length) && length > 0 ? length : 1;
}

bool Workbench::animating() const {
    if (!session_.playing) return false;
    const auto range = playback_range();
    return range.end > range.start;
}

void Workbench::advance(double seconds) {
    if (!animating()) return;
    const auto [start, end] = playback_range();
    const auto length = end - start;
    const auto passed = std::fmod(session_.time - start + seconds * stage()->GetTimeCodesPerSecond(), length);
    session_.time = start + (passed < 0 ? passed + length : passed);
}

} // namespace kumiusd::workbench
