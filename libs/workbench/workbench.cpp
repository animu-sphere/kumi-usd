#include <workbench/workbench.hpp>
#include "commands/stage_queries.hpp"
#pragma warning(push, 0)
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usdGeom/camera.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/metrics.h>
#include <pxr/usd/usdGeom/tokens.h>
#pragma warning(pop)
#include <algorithm>
#include <cmath>
#include <unordered_set>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::workbench {

// The commands themselves are in commands/. This is what they have in common, and what can be asked.

using usd::Diagnostic;

namespace {

// Whether a property is shown in the prim tree.
bool has_column(const SdfPath& path) {
    if (!path.IsPrimPropertyPath()) return false;
    const auto& name = path.GetNameToken();
    return name == UsdGeomTokens->visibility || name == UsdGeomTokens->guideVisibility ||
           name == UsdGeomTokens->modelDrawMode;
}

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
    // A display name is metadata of a prim, and the paths do not tell which metadata changed.
    if (session_.browsing.display_names &&
        std::ranges::any_of(changes.changed, [](const SdfPath& path) { return path.IsPrimPath(); }))
        prim_rows_outdated_ = true;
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

bool Workbench::selection_can_become(bool active) const {
    return std::ranges::any_of(session_.selection, [&](const SdfPath& path) {
        const auto prim = stage()->GetPrimAtPath(path);
        return activatable(prim) && prim.IsActive() != active;
    });
}

bool Workbench::selection_has_visibility() const {
    return std::ranges::any_of(session_.selection, [this](const SdfPath& path) {
        const auto prim = stage()->GetPrimAtPath(path);
        return prim && prim.IsActive() && !in_instance(prim) && UsdGeomImageable(prim);
    });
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
