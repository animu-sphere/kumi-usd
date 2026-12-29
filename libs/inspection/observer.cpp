#include <inspection/observer.hpp>
#include <workbench/value_text.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/stringUtils.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/modelAPI.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stagePopulationMask.h>
#include <pxr/usd/usdGeom/metrics.h>
#pragma warning(pop)
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::inspection {

using workbench::one_line;
using Why = Unavailable::Why;

namespace {

std::optional<Unavailable> bad_count(std::size_t count, std::size_t limit) {
    if (count > 0 && count <= limit) return std::nullopt;
    return Unavailable{Why::invalid, "A page has from 1 to " + std::to_string(limit) + " rows"};
}

const Unavailable no_object{Why::missing, "The stage has nothing at this path"};

// Goes through the prims below a root in the order of the tree, and can start anywhere. UsdPrimRange cannot.
class Walk {
public:
    Walk(const UsdPrim& root, const PrimQuery& query)
        : root_(root), levels_(query.levels), shown_(workbench::predicate(query.kinds)),
          prototypes_(query.kinds.prototypes && root.IsPseudoRoot() ? root.GetStage()->GetPrototypes()
                                                                    : std::vector<UsdPrim>{}) {}

    // Whether the walk would come to this prim, which is the root or below it.
    bool reaches(const UsdPrim& prim) const {
        for (auto each = prim; each != root_; each = each.GetParent())
            if (!each || !shown_(each) || (each.IsPrototype() && prototypes_.empty())) return false;
        return depth(prim) <= levels_.value_or(depth(prim));
    }
    UsdPrim first_child(const UsdPrim& prim) const {
        const auto children = prim.GetFilteredChildren(shown_);
        if (!children.empty()) return children.front();
        return prim.IsPseudoRoot() && !prototypes_.empty() ? prototypes_.front() : UsdPrim();
    }
    // Invalid after the last one.
    UsdPrim after(UsdPrim prim) const {
        if (depth(prim) < levels_.value_or(depth(prim) + 1))
            if (const auto child = first_child(prim)) return child;
        for (; prim != root_; prim = prim.GetParent())
            if (const auto sibling = next_sibling(prim)) return sibling;
        return {};
    }

private:
    std::size_t depth(const UsdPrim& prim) const {
        return prim.GetPath().GetPathElementCount() - root_.GetPath().GetPathElementCount();
    }
    // The prototypes follow the other prims below the stage's root.
    UsdPrim next_sibling(const UsdPrim& prim) const {
        if (prim.IsPrototype()) {
            const auto found = std::ranges::find(prototypes_, prim);
            return found == prototypes_.end() || found + 1 == prototypes_.end() ? UsdPrim() : *(found + 1);
        }
        if (const auto sibling = prim.GetFilteredNextSibling(shown_)) return sibling;
        return prim.GetPath().IsRootPrimPath() && !prototypes_.empty() ? prototypes_.front() : UsdPrim();
    }

    UsdPrim root_;
    std::optional<std::size_t> levels_;
    Usd_PrimFlagsPredicate shown_;
    std::vector<UsdPrim> prototypes_; // Only if the walk includes them.
};

Prim prim_of(const UsdPrim& prim, const Walk& walk) {
    TfToken kind;
    if (!prim.IsPseudoRoot()) UsdModelAPI(prim).GetKind(&kind);
    return {.path = prim.GetPath(),
            .type = one_line(prim.GetTypeName().GetString()),
            .kind = one_line(kind.GetString()),
            .active = prim.IsActive(),
            .defined = prim.IsDefined(),
            .abstract = prim.IsAbstract(),
            .instance = prim.IsInstance(),
            .in_instance = prim.IsInstanceProxy() || prim.IsInPrototype(),
            .unloaded = workbench::unloaded(prim),
            .children = bool(walk.first_child(prim))};
}

} // namespace

Observer::Observer(const workbench::Workbench& workbench, const DiagnosticLog& log, const Host* host)
    : workbench_(workbench), log_(log), host_(host) {}

State Observer::state() const {
    return {workbench_.revision(),
            host_ ? host_->last_frame() : Unavailable{Why::unsupported, "There is no window that shows the stage"}};
}

std::optional<Unavailable> Observer::unreadable(const std::optional<Revision>& revision) const {
    if (!workbench_.stage()) return Unavailable{Why::missing, "No stage is open"};
    if (!workbench_.settled())
        return Unavailable{Why::outdated, "The stage has changed, and the application has not taken that in yet"};
    if (revision && *revision != workbench_.revision())
        return Unavailable{Why::outdated, "The stage is no longer at revision " + std::to_string(*revision) +
                                              ", but at revision " + std::to_string(workbench_.revision())};
    return std::nullopt;
}

std::optional<Unavailable> Observer::unreadable(const Page& page) const {
    if (const auto why = bad_count(page.count, Page::count_limit)) return why;
    if (page.time && !std::isfinite(*page.time)) return Unavailable{Why::invalid, "The time is not a finite number"};
    if (page.first > 0 && !(page.revision && page.time))
        return Unavailable{Why::invalid, "Only the first page can do without the revision and the time of the others"};
    return unreadable(page.revision);
}

template<class Rows> Observed<Paged<Rows>> Observer::paged(Rows content, std::size_t total, const Page& page) const {
    if (page.first > 0 && page.first >= total) return Unavailable{Why::invalid, "The page starts after the last row"};
    Paged<Rows> result{state(), std::move(content), page.first, total, {}};
    if (total - page.first > page.count)
        result.next =
            Page{page.first + page.count, page.count, workbench_.revision(), page.time.value_or(workbench_.time())};
    return result;
}

template<class Rows, class Row>
Observed<Paged<Rows>> Observer::cut(Rows content, std::vector<Row> Rows::* rows, const Page& page) const {
    auto& all = content.*rows;
    const auto total = all.size();
    const auto first = std::min(page.first, total);
    const auto last = first + std::min(page.count, total - first);
    all.erase(all.begin() + std::ptrdiff_t(last), all.end());
    all.erase(all.begin(), all.begin() + std::ptrdiff_t(first));
    return paged(std::move(content), total, page);
}

Observed<Session> Observer::session() const {
    if (auto why = unreadable(std::optional<Revision>())) return *std::move(why);
    const auto& from = workbench_;
    const auto view = [&]() -> Observed<GfCamera> {
        if (auto camera = from.known_camera()) return *std::move(camera);
        return Unavailable{Why::unmeasured, "The view has not been needed since the stage last changed"};
    };
    const auto controls = [&]() -> Observed<Session::Controls> {
        const auto* renderer = from.renderer();
        if (!renderer) return Unavailable{Why::unsupported, "There is no renderer"};
        return Session::Controls{renderer->id(),        renderer->choices(),  renderer->outputs(), renderer->settings(),
                                 renderer->can_pause(), renderer->can_stop(), renderer->paused(),  renderer->stopped()};
    };
    Session result{.state = state(),
                   .stage = from.stage()->GetRootLayer()->GetIdentifier(),
                   .selected = from.selection().size(),
                   .property = from.property(),
                   .slice = from.value_slice(),
                   .search = from.search(),
                   .kinds = from.prim_kinds(),
                   .display_names = from.uses_display_names(),
                   .pick_mode = from.pick_mode(),
                   .prim_info = from.prim_info(),
                   .time = from.time(),
                   .playing = from.playing(),
                   .playback_range = from.playback_range(),
                   .frame_length = from.frame_length(),
                   .camera = from.scene_camera(),
                   .view = view(),
                   .display = from.display(),
                   .renderer = controls()};
    for (std::size_t i = 0; i < std::min(result.selected, Session::selection_limit); ++i) {
        Session::Selected row{.path = from.selection()[i]};
        if (const auto found = from.selected_instances().find(row.path); found != from.selected_instances().end()) {
            const auto& indices = found->second;
            row.instances = indices.size();
            for (auto index = indices.begin();
                 index != indices.end() && row.first_instances.size() < Session::instance_limit; ++index)
                row.first_instances.push_back(*index);
        }
        result.selection.push_back(std::move(row));
    }
    return result;
}

Observed<Stage> Observer::stage() const {
    if (auto why = unreadable(std::optional<Revision>())) return *std::move(why);
    const auto stage = workbench_.stage();
    return Stage{.state = state(),
                 .root_layer = stage->GetRootLayer()->GetIdentifier(),
                 .default_prim = one_line(stage->GetRootLayer()->GetDefaultPrim().GetString()),
                 .up_axis = UsdGeomGetStageUpAxis(stage).GetString(),
                 .meters_per_unit = UsdGeomGetStageMetersPerUnit(stage),
                 .range = {stage->GetStartTimeCode(), stage->GetEndTimeCode()},
                 .time_codes_per_second = stage->GetTimeCodesPerSecond(),
                 .frames_per_second = stage->GetFramesPerSecond(),
                 .used_layers = stage->GetUsedLayers().size(),
                 .masked = stage->GetPopulationMask() != UsdStagePopulationMask::All()};
}

Observed<Prims> Observer::prims(const PrimQuery& query) const {
    if (auto why = bad_count(query.count, PrimQuery::count_limit)) return *std::move(why);
    if (!query.after.IsEmpty() && !query.revision)
        return Unavailable{Why::invalid, "Only the first page can do without the revision of the others"};
    if (auto why = unreadable(query.revision)) return *std::move(why);
    const auto at = [&](const SdfPath& path) {
        return path.IsAbsoluteRootOrPrimPath() ? workbench_.stage()->GetPrimAtPath(path) : UsdPrim();
    };
    const auto root = at(query.root);
    if (!root) return Unavailable{Why::missing, "The stage has no prim at this path"};
    const Walk walk(root, query);

    auto prim = root;
    if (!query.after.IsEmpty()) {
        const auto last = at(query.after);
        if (!last || !query.after.HasPrefix(query.root) || !walk.reaches(last))
            return Unavailable{Why::invalid, "The prim to continue after is not one of those asked for"};
        prim = walk.after(last);
    }
    const auto wanted = TfStringToLowerAscii(query.name);
    Prims result{.state = state()};
    SdfPath last;
    for (std::size_t visited = 0; prim; prim = walk.after(prim), ++visited) {
        if (result.rows.size() == query.count || visited == PrimQuery::visit_limit) {
            result.next = query;
            result.next->after = last;
            result.next->revision = workbench_.revision();
            break;
        }
        last = prim.GetPath();
        // The root of the stage has no name of its own.
        if (wanted.empty() || (!prim.IsPseudoRoot() &&
                               TfStringToLowerAscii(prim.GetName().GetString()).find(wanted) != std::string::npos))
            result.rows.push_back(prim_of(prim, walk));
    }
    return result;
}

Observed<Paged<workbench::PropertyRows>> Observer::properties(const SdfPath& path, const Page& page) const {
    if (auto why = unreadable(page)) return *std::move(why);
    const auto stage = workbench_.stage();
    if (!path.IsAbsoluteRootOrPrimPath() || !stage->GetPrimAtPath(path)) return no_object;
    auto rows = workbench::read_property_rows(stage, path, page.time.value_or(workbench_.time()), workbench_.revision(),
                                              page.first, page.count);
    const auto total = rows.total;
    return paged(std::move(rows), total, page);
}

Observed<Paged<workbench::ValueRows>> Observer::value(const SdfPath& path, const Page& page) const {
    using workbench::ValueRows;
    if (auto why = unreadable(page)) return *std::move(why);
    const auto stage = workbench_.stage();
    if (!path.IsAbsolutePath() || !path.IsPrimPropertyPath() || !stage->GetPropertyAtPath(path)) return no_object;
    // The slice only matters to an array, of which no more than the page is read.
    const auto first = std::int64_t(std::min<std::size_t>(page.first, INT64_MAX / 2));
    auto rows = workbench::read_value_rows(stage, path, {first, first + std::int64_t(page.count), 1},
                                           page.time.value_or(workbench_.time()), workbench_.revision());
    if (rows.kind == ValueRows::Kind::array) {
        const auto total = rows.size;
        return paged(std::move(rows), total, page);
    }
    return rows.kind == ValueRows::Kind::spline ? cut(std::move(rows), &ValueRows::knots, page)
                                                : cut(std::move(rows), &ValueRows::rows, page);
}

Observed<Paged<workbench::MetadataRows>> Observer::metadata(const SdfPath& path, const Page& page) const {
    if (auto why = unreadable(page)) return *std::move(why);
    if (!path.IsAbsolutePath() || !workbench_.stage()->GetObjectAtPath(path)) return no_object;
    return cut(workbench::read_metadata_rows(workbench_.stage(), path, workbench_.revision()),
               &workbench::MetadataRows::rows, page);
}

Observed<Paged<workbench::LayerRows>> Observer::layers(const SdfPath& path, const Page& page) const {
    if (auto why = unreadable(page)) return *std::move(why);
    if (!path.IsAbsolutePath() || !workbench_.stage()->GetObjectAtPath(path)) return no_object;
    return cut(workbench::read_layer_rows(workbench_.stage(), path, page.time.value_or(workbench_.time()),
                                          workbench_.revision()),
               &workbench::LayerRows::rows, page);
}

Observed<Paged<workbench::CompositionRows>> Observer::composition(const SdfPath& path, const Page& page) const {
    if (auto why = unreadable(page)) return *std::move(why);
    if (!path.IsAbsolutePath() || !workbench_.stage()->GetObjectAtPath(path)) return no_object;
    return cut(workbench::read_composition_rows(workbench_.stage(), path, workbench_.revision()),
               &workbench::CompositionRows::rows, page);
}

Observed<Presentation> Observer::presentation() const {
    if (!host_) return Unavailable{Why::unsupported, "There is no window that shows the stage"};
    return host_->presentation();
}

Observed<Diagnostics> Observer::diagnostics(std::uint64_t after, std::size_t count) const {
    if (auto why = bad_count(count, DiagnosticLog::capacity)) return *std::move(why);
    if (after > log_.last()) return Unavailable{Why::invalid, "There is no message with this number yet"};
    Diagnostics result{.state = state()};
    const auto& kept = log_.kept();
    const auto dropped = log_.last() - kept.size(); // Their numbers are the lowest.
    result.dropped = dropped - std::min(after, dropped);
    for (auto i = std::size_t(std::max(after, dropped) - dropped); i < kept.size() && result.rows.size() < count; ++i)
        result.rows.push_back(kept[i]);
    if (!result.rows.empty() && result.rows.back().number < log_.last()) result.next = result.rows.back().number;
    return result;
}

std::optional<Unavailable> Observer::hydra_unreadable() const {
    if (auto why = unreadable(std::optional<Revision>())) return why;
    const auto frame = state().frame;
    if (!frame) return frame.unavailable();
    if (frame->revision != workbench_.revision())
        return Unavailable{Why::outdated, "The stage has changed, and no frame has passed that on to Hydra yet"};
    return std::nullopt;
}

Observed<HydraScenes> Observer::hydra_scenes() const {
    if (auto why = hydra_unreadable()) return *std::move(why);
    HydraScenes result{state(), hydra::SceneIndices::list()};
    result.total = result.rows.size();
    if (result.total > HydraScenes::row_limit) result.rows.resize(HydraScenes::row_limit);
    return result;
}

Observed<const hydra::SceneIndices*> Observer::look(HydraQuery& query) const {
    if (auto why = bad_count(query.count, HydraQuery::count_limit)) return *std::move(why);
    if (!query.prim.IsAbsolutePath() || !query.prim.IsAbsoluteRootOrPrimPath())
        return Unavailable{Why::invalid, "The path is not the absolute path of a prim"};
    if (query.first > 0 && !query.scene)
        return Unavailable{Why::invalid, "Only the first page can do without the scene's number of the others"};
    if (auto why = hydra_unreadable()) return *std::move(why);
    const auto entries = hydra::SceneIndices::list();
    std::erase_if(watched_, [&](const auto& each) {
        return std::ranges::find(entries, each.first, &hydra::SceneIndexEntry::key) == entries.end();
    });
    if (entries.empty()) return Unavailable{Why::missing, "Hydra has no scene index with a name"};
    if (query.index.empty()) query.index = entries.front().key;
    if (std::ranges::find(entries, query.index, &hydra::SceneIndexEntry::key) == entries.end())
        return Unavailable{Why::missing, "Hydra has no scene index with this key"};
    auto& [scene, number] = watched_[query.index];
    scene.choose(query.index);
    if (scene.take_changes()) number = ++last_number_;
    if (query.scene && *query.scene != number)
        return Unavailable{Why::outdated, "The scene in Hydra has changed since, as it also does when time passes"};
    query.scene = number;
    return &scene;
}

template<class Page> Observed<Page> Observer::finish(Page page) const {
    const auto& query = page.query;
    if (query.first > 0 && query.first >= page.total)
        return Unavailable{Why::invalid, "The page starts after the last row"};
    if (page.total - query.first > query.count) {
        page.next = query;
        page.next->first += query.count;
    }
    return page;
}

Observed<HydraPage<hydra::ScenePrim>> Observer::hydra_prims(const HydraQuery& asked) const {
    HydraPage<hydra::ScenePrim> result{.state = state(), .query = asked};
    auto& query = result.query;
    if (!query.source.empty()) return Unavailable{Why::invalid, "Prims are not in a data source"};
    const auto scene = look(query);
    if (!scene) return scene.unavailable();
    auto children = (*scene)->children(query.prim, query.first, query.count);
    // One that only holds others may have nothing of its own.
    if (children.total == 0 && !(*scene)->has(query.prim))
        return Unavailable{Why::missing, "The scene index has no prim at this path"};
    result.rows = std::move(children.rows);
    result.total = children.total;
    return finish(std::move(result));
}

Observed<HydraPage<hydra::DataSource>> Observer::hydra_sources(const HydraQuery& asked) const {
    HydraPage<hydra::DataSource> result{.state = state(), .query = asked};
    auto& query = result.query;
    const auto scene = look(query);
    if (!scene) return scene.unavailable();
    const hydra::DataSourcePath path(query.source.begin(), query.source.end());
    if (!(*scene)->has(query.prim)) return Unavailable{Why::missing, "The scene index has no prim at this path"};
    if (!path.empty() && !(*scene)->has(query.prim, path))
        return Unavailable{Why::missing, "The prim has no such data source"};
    auto sources = (*scene)->data_sources(query.prim, path, query.first, query.count);
    result.rows = std::move(sources.rows);
    result.total = sources.total;
    return finish(std::move(result));
}

Observed<HydraValue> Observer::hydra_value(const HydraQuery& asked) const {
    HydraValue result{{.state = state(), .query = asked}};
    auto& query = result.query;
    const auto scene = look(query);
    if (!scene) return scene.unavailable();
    const hydra::DataSourcePath path(query.source.begin(), query.source.end());
    if (path.empty() || !(*scene)->has(query.prim, path))
        return Unavailable{Why::missing, "The prim has no such data source"};
    const auto value = (*scene)->value(query.prim, path);
    if (!value) return Unavailable{Why::missing, "This data source has no value of its own"};
    if (value->IsEmpty()) return finish(std::move(result));
    result.type = one_line(value->GetTypeName());
    result.array = value->IsArrayValued();
    if (result.array) {
        result.total = value->GetArraySize();
        const auto first = std::min(query.first, result.total);
        std::vector<std::size_t> elements(std::min(query.count, result.total - first));
        std::iota(elements.begin(), elements.end(), first);
        auto lines = workbench::describe_each(*value, elements);
        for (std::size_t i = 0; i < lines.size(); ++i)
            result.rows.push_back({std::to_string(elements[i]), std::move(lines[i])});
    } else {
        auto lines = workbench::lines_of(*value, HydraValue::line_limit, result.complete);
        result.total = lines.size();
        for (auto i = query.first; i < lines.size() && result.rows.size() < query.count; ++i)
            result.rows.push_back({{}, std::move(lines[i])});
    }
    return finish(std::move(result));
}

Observed<Flags> Observer::debug_flags(const FlagQuery& query) const {
    if (auto why = bad_count(query.count, FlagQuery::count_limit)) return *std::move(why);
    const auto wanted = TfStringToLowerAscii(query.name);
    Flags result;
    for (auto& flag : workbench::debug_flags()) {
        if (flag.name <= query.after || TfStringToLowerAscii(flag.name).find(wanted) == std::string::npos) continue;
        if (result.rows.size() == query.count) {
            result.next = FlagQuery{query.name, result.rows.back().name, query.count};
            break;
        }
        result.rows.push_back(std::move(flag));
    }
    return result;
}

} // namespace kumiusd::inspection
