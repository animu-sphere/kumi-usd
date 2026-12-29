#include <automation/json_values.hpp>
#include <automation/observation_text.hpp>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::automation {

using namespace inspection;

namespace {

constexpr auto names_of(PropertyRow::State) { return std::array{"value", "none", "blocked"}; }
constexpr auto names_of(ValueRows::Kind) { return std::array{"none", "single", "array", "targets", "spline"}; }
constexpr auto names_of(hydra::DataSource::Kind) {
    return std::array{"container", "vector", "value", "block", "unknown"};
}
constexpr auto names_of(LayerRow::State) { return std::array{"used", "muted", "missing"}; }
constexpr auto names_of(LoggedDiagnostic::Source) { return std::array{"command", "stage", "application", "graphics"}; }
constexpr auto names_of(usd::Diagnostic::Severity) { return std::array{"warning", "error"}; }
constexpr auto names_of(Unavailable::Why) {
    return std::array{"invalid", "missing", "outdated", "unmeasured", "unsupported"};
}
template<class E> JsValue name(E value) { return JsValue(names_of(value).at(std::size_t(value))); }

template<class T, class F> JsValue write_observed(const Observed<T>& observed, F&& of) {
    if (observed) return JsValue(of(*observed));
    return JsObject{{"unavailable", write_unavailable(observed.unavailable())}};
}
JsValue write_time(const Observed<double>& time) {
    return write_observed(time, [](double value) { return write(value); });
}
template<class Row, class F> JsArray write_rows(const std::vector<Row>& rows, F&& of) {
    JsArray result;
    for (const auto& row : rows) result.push_back(JsValue(JsObject(of(row))));
    return result;
}
template<class T> JsObject write_struct(T value) {
    return write_members([&](auto&& visit) { fields(value, visit); });
}
JsValue write_vector(const GfVec3d& value) { return JsArray{write(value[0]), write(value[1]), write(value[2])}; }

template<class V> void prim_query_fields(PrimQuery& query, V&& visit) {
    visit("root", query.root);
    visit("levels", query.levels);
    visit("name", query.name);
    fields(query.kinds, visit);
    visit("count", query.count);
    visit("after", query.after);
    visit("revision", query.revision);
}
template<class V> void page_fields(SdfPath& path, Page& page, V&& visit) {
    visit("path", path);
    visit("first", page.first);
    visit("count", page.count);
    visit("revision", page.revision);
    visit("time", page.time);
}

template<class V> void hydra_query_fields(HydraQuery& query, V&& visit) {
    visit("index", query.index);
    visit("prim", query.prim);
    visit("source", query.source);
    visit("first", query.first);
    visit("count", query.count);
    visit("scene", query.scene);
}
template<class V> void flag_query_fields(FlagQuery& query, V&& visit) {
    visit("name", query.name);
    visit("after", query.after);
    visit("count", query.count);
}

JsObject write_state(const State& state) {
    return {{"revision", write(state.revision)}, {"frame", write_observed(state.frame, [](const Frame& frame) {
                                                      return JsObject{{"id", write(frame.id)},
                                                                      {"revision", write(frame.revision)},
                                                                      {"time", write(frame.time)},
                                                                      {"first", write(frame.first)},
                                                                      {"final", write(frame.final)},
                                                                      {"width", write(int(frame.width))},
                                                                      {"height", write(int(frame.height))}};
                                                  })}};
}

JsObject write_view(const GfCamera& camera) {
    const auto& transform = camera.GetTransform();
    const bool perspective = camera.GetProjection() == GfCamera::Perspective;
    return {{"position", write_vector(transform.ExtractTranslation())},
            {"direction", write_vector(transform.TransformDir(GfVec3d(0, 0, -1)))},
            {"up", write_vector(transform.TransformDir(GfVec3d(0, 1, 0)))},
            {"projection", JsValue(perspective ? "perspective" : "orthographic")},
            {"horizontal_aperture", write(double(camera.GetHorizontalAperture()))},
            {"vertical_aperture", write(double(camera.GetVerticalAperture()))},
            {"focal_length", write(double(camera.GetFocalLength()))},
            {"focus_distance", write(double(camera.GetFocusDistance()))},
            {"near", write(double(camera.GetClippingRange().GetMin()))},
            {"far", write(double(camera.GetClippingRange().GetMax()))}};
}

JsValue write_controls(const Session::Controls& controls) {
    std::vector<std::pair<TfToken, SettingValue>> values, initial;
    for (const auto& setting : controls.settings) {
        values.emplace_back(setting.key, setting.value);
        initial.emplace_back(setting.key, setting.initial);
    }
    auto settings = write(values).GetJsArray();
    const auto first = write(initial).GetJsArray();
    for (std::size_t i = 0; i < settings.size(); ++i) {
        auto setting = settings[i].GetJsObject();
        setting["name"] = write(controls.settings[i].name);
        setting["initial"] = first[i].GetJsObject().at("value");
        settings[i] = setting;
    }
    JsArray outputs;
    for (const auto& output : controls.outputs) outputs.push_back(write(output));
    JsArray choices;
    for (const auto& [id, name] : controls.choices)
        choices.push_back(JsObject{{"id", write(id)}, {"name", write(name)}});
    return JsObject{{"id", write(controls.id)},
                    {"choices", choices},
                    {"outputs", outputs},
                    {"settings", settings},
                    {"can_pause", write(controls.can_pause)},
                    {"can_stop", write(controls.can_stop)},
                    {"paused", write(controls.paused)},
                    {"stopped", write(controls.stopped)}};
}

// What the pages of all lists have in common.
template<class Rows> JsObject write_page(const Paged<Rows>& page, SdfPath path, JsArray rows) {
    auto result = write_state(page.state);
    JsObject asset{{"path", write(path)}};
    if (page.next) {
        auto next = *page.next;
        asset["next"] = write_members([&](auto&& visit) { page_fields(path, next, visit); });
    }
    result["asset"] = asset;
    result["rows"] = rows;
    result["first"] = write(page.first);
    result["total"] = write(page.total);
    return result;
}

template<class Row> JsObject write_hydra_page(const HydraPage<Row>& page, JsArray rows) {
    auto result = write_state(page.state);
    const auto& query = page.query;
    JsObject asset{{"index", write(query.index)}, {"prim", write(query.prim)}, {"source", write(query.source)}};
    if (page.next) {
        auto next = *page.next;
        asset["next"] = write_members([&](auto&& visit) { hydra_query_fields(next, visit); });
    }
    result["asset"] = asset;
    result["rows"] = rows;
    result["first"] = write(query.first);
    result["total"] = write(page.total);
    result["scene"] = write(query.scene);
    return result;
}

} // namespace

JsObject write_unavailable(const Unavailable& unavailable) {
    return {{"why", name(unavailable.why)}, {"reason", write(unavailable.reason)}};
}

JsArray write_diagnostics(const std::vector<usd::Diagnostic>& diagnostics) {
    return write_rows(diagnostics, [](const usd::Diagnostic& diagnostic) {
        const auto message = one_line(diagnostic.message, DiagnosticLog::message_limit);
        return JsObject{{"severity", name(diagnostic.severity)}, {"asset", JsObject{{"message", write(message)}}}};
    });
}

JsObject write_observation(const Session& session) {
    auto result = write_state(session.state);
    result["asset"] = JsObject{
        {"stage", write(session.stage)}, {"property", write(session.property)}, {"camera", write(session.camera)}};
    result["selected"] = write(session.selected);
    result["selection"] = write_rows(session.selection, [](const Session::Selected& row) {
        JsArray instances;
        for (const auto index : row.first_instances) instances.push_back(write(index));
        return JsObject{{"asset", JsObject{{"path", write(row.path)}}},
                        {"instances", write(row.instances)},
                        {"first_instances", instances}};
    });
    result["slice"] = JsObject{{"start", write(session.slice.start)},
                               {"stop", write(session.slice.stop)},
                               {"step", write(session.slice.step)}};
    result["search"] = write(session.search);
    result["kinds"] = write_struct(session.kinds);
    result["display_names"] = write(session.display_names);
    result["pick_mode"] = write(session.pick_mode);
    result["prim_info"] = write(session.prim_info);
    result["time"] = write(session.time);
    result["playing"] = write(session.playing);
    result["playback_range"] =
        JsObject{{"start", write(session.playback_range.start)}, {"end", write(session.playback_range.end)}};
    result["frame_length"] = write(session.frame_length);
    result["view"] = write_observed(session.view, write_view);
    const auto& display = session.display;
    result["display"] = JsObject{{"shading", write(display.shading)},
                                 {"complexity", write(display.complexity)},
                                 {"purposes", write_struct(display.purposes)},
                                 {"lights", write_struct(display.lights)},
                                 {"boxes", write_struct(display.boxes)},
                                 {"background", write(display.background)},
                                 {"hud", write_struct(display.heads_up)},
                                 {"output", write(display.output)},
                                 {"clipping", write_struct(display.clipping)},
                                 {"fov", write(display.fov)},
                                 {"aspect", write(display.aspect)},
                                 {"camera_guides", write_struct(display.guides)}};
    result["renderer"] = write_observed(session.renderer, write_controls);
    return result;
}

JsObject write_observation(const Stage& stage) {
    auto result = write_state(stage.state);
    result["asset"] = JsObject{{"root_layer", write(stage.root_layer)},
                               {"default_prim", write(stage.default_prim)},
                               {"up_axis", write(stage.up_axis)}};
    result["meters_per_unit"] = write(stage.meters_per_unit);
    result["start"] = write(stage.range.start);
    result["end"] = write(stage.range.end);
    result["time_codes_per_second"] = write(stage.time_codes_per_second);
    result["frames_per_second"] = write(stage.frames_per_second);
    result["used_layers"] = write(stage.used_layers);
    result["masked"] = write(stage.masked);
    return result;
}

JsObject write_observation(const Prims& prims) {
    auto result = write_state(prims.state);
    result["rows"] = write_rows(prims.rows, [](const Prim& prim) {
        return JsObject{
            {"asset", JsObject{{"path", write(prim.path)}, {"type", write(prim.type)}, {"kind", write(prim.kind)}}},
            {"active", write(prim.active)},
            {"defined", write(prim.defined)},
            {"abstract", write(prim.abstract)},
            {"instance", write(prim.instance)},
            {"in_instance", write(prim.in_instance)},
            {"unloaded", write(prim.unloaded)},
            {"children", write(prim.children)}};
    });
    JsObject asset;
    if (prims.next) {
        auto next = *prims.next;
        asset["next"] = write_members([&](auto&& visit) { prim_query_fields(next, visit); });
    }
    result["asset"] = asset;
    return result;
}

JsObject write_observation(const Paged<PropertyRows>& page) {
    const auto& content = page.content;
    auto result = write_page(page, content.prim, write_rows(content.rows, [](const PropertyRow& row) {
                                 return JsObject{{"asset", JsObject{{"name", write(row.name)},
                                                                    {"value", write(row.value)},
                                                                    {"targets", write(row.targets)}}},
                                                 {"relationship", write(row.relationship)},
                                                 {"animated", write(row.animated)},
                                                 {"state", name(row.state)}};
                             }));
    result["time"] = write(content.time);
    result["in_instance"] = write(content.in_instance);
    result["variant_sets"] = write_rows(content.variant_sets, [](const VariantSetRow& row) {
        JsArray variants;
        for (const auto& variant : row.variants) variants.push_back(write(variant));
        return JsObject{
            {"asset", JsObject{{"name", write(row.name)}, {"variants", variants}, {"selection", write(row.selection)}}},
            {"in_session", write(row.in_session)}};
    });
    return result;
}

JsObject write_observation(const Paged<ValueRows>& page) {
    const auto& content = page.content;
    const bool spline = content.kind == ValueRows::Kind::spline;
    auto rows =
        spline ? write_rows(content.knots,
                            [](const KnotRow& row) {
                                return JsObject{{"asset", JsObject{{"time", write(row.time)},
                                                                   {"value", write(row.value)},
                                                                   {"before", write(row.before)},
                                                                   {"after", write(row.after)}}},
                                                {"interpolation", write(row.interpolation)}};
                            })
               : write_rows(content.rows, [](const ValueRow& row) {
                     return JsObject{{"asset", JsObject{{"value", write(row.value)}}}, {"index", write(row.index)}};
                 });
    auto result = write_page(page, content.object, std::move(rows));
    auto asset = result["asset"].GetJsObject();
    asset["type"] = write(content.type);
    result["asset"] = asset;
    result["kind"] = name(content.kind);
    result["state"] = name(content.state);
    result["time"] = write(content.time);
    result["animated"] = write(content.animated);
    result["size"] = write(content.size);
    result["complete"] = write(content.complete);
    if (spline) result["extrapolation"] = write(content.extrapolation);
    return result;
}

JsObject write_observation(const Paged<MetadataRows>& page) {
    return write_page(page, page.content.object, write_rows(page.content.rows, [](const MetadataRow& row) {
                          return JsObject{{"asset", JsObject{{"name", write(row.name)}, {"value", write(row.value)}}}};
                      }));
}

JsObject write_observation(const Paged<LayerRows>& page) {
    auto result = write_page(page, page.content.object, write_rows(page.content.rows, [](const LayerRow& row) {
                                 return JsObject{{"asset", JsObject{{"layer", write(row.layer)},
                                                                    {"offset", write(row.offset)},
                                                                    {"path", write(row.path)},
                                                                    {"value", write(row.value)}}},
                                                 {"depth", write(row.depth)},
                                                 {"state", name(row.state)}};
                             }));
    result["time"] = write(page.content.time);
    return result;
}

JsObject write_observation(const Paged<CompositionRows>& page) {
    return write_page(page, page.content.prim, write_rows(page.content.rows, [](const CompositionRow& row) {
                          return JsObject{{"asset", JsObject{{"layer", write(row.layer)}, {"path", write(row.path)}}},
                                          {"depth", write(row.depth)},
                                          {"arc", write(row.arc)},
                                          {"has_opinion", write(row.has_opinion)},
                                          {"contributes", write(row.contributes)}};
                      }));
}

JsObject write_observation(const Presentation& presentation) {
    return {{"renderer", write(presentation.renderer)},
            {"hgi", write(presentation.hgi)},
            {"transfers", write_observed(presentation.transfers,
                                         [](const Presentation::Transfers& transfers) {
                                             return JsObject{{"mode", write(transfers.mode)},
                                                             {"fallback", write(transfers.fallback)},
                                                             {"gpu_copies", write(transfers.gpu_copies)},
                                                             {"gpu_copied_bytes", write(transfers.gpu_copied_bytes)},
                                                             {"cpu_uploads", write(transfers.cpu_uploads)},
                                                             {"cpu_downloads", write(transfers.cpu_downloads)},
                                                             {"cpu_readbacks", write(transfers.cpu_readbacks)}};
                                         })},
            {"ui_copies", write(presentation.ui_copies)},
            {"ui_copied_bytes", write(presentation.ui_copied_bytes)},
            {"frames", write(presentation.frames)},
            {"swapchains", write(presentation.swapchains)},
            {"glyph_uploads", write(presentation.glyph_uploads)},
            {"readbacks", write(presentation.readbacks)},
            {"timings", write_observed(presentation.timings,
                                       [](const Presentation::Timings& times) {
                                           return JsObject{{"frame", write(times.frame)},
                                                           {"cpu_render", write_time(times.cpu_render)},
                                                           {"cpu_renderer", write_time(times.cpu_renderer)},
                                                           {"cpu_fence_wait", write(times.cpu_fence_wait)},
                                                           {"cpu_swapchain_wait", write(times.cpu_swapchain_wait)},
                                                           {"cpu_idle_wait", write(times.cpu_idle_wait)},
                                                           {"gpu_span", write_time(times.gpu_span)},
                                                           {"gpu_renderer", write_time(times.gpu_renderer)},
                                                           {"gpu_copy", write_time(times.gpu_copy)},
                                                           {"gpu_swapchain_wait", write_time(times.gpu_swapchain_wait)},
                                                           {"gpu_ui", write_time(times.gpu_ui)}};
                                       })},
            {"memory", write_observed(presentation.memory, [](const Presentation::Memory& memory) {
                 return JsObject{{"total", write(memory.total)},
                                 {"primvars", write(memory.primvars)},
                                 {"topology", write(memory.topology)},
                                 {"shaders", write(memory.shaders)},
                                 {"textures", write(memory.textures)}};
             })}};
}

JsObject write_observation(const Diagnostics& diagnostics, std::size_t count) {
    auto result = write_state(diagnostics.state);
    result["rows"] = write_rows(diagnostics.rows, [](const LoggedDiagnostic& row) {
        return JsObject{{"asset", JsObject{{"message", write(row.message)}}},
                        {"number", write(row.number)},
                        {"source", name(row.source)},
                        {"command", write(std::string(row.command))},
                        {"severity", name(row.severity)},
                        {"revision", write(row.revision)},
                        {"frame", write(row.frame)}};
    });
    result["dropped"] = write(diagnostics.dropped);
    JsObject asset;
    if (diagnostics.next) asset["next"] = JsObject{{"after", write(*diagnostics.next)}, {"count", write(count)}};
    result["asset"] = asset;
    return result;
}

// The names of scene indices, types and data sources can come from a primvar or a plugin, so they count as the asset's.
JsObject write_observation(const HydraScenes& scenes) {
    auto result = write_state(scenes.state);
    result["rows"] = write_rows(scenes.rows, [](const hydra::SceneIndexEntry& row) {
        return JsObject{{"asset", JsObject{{"index", write(row.key)}, {"name", write(row.name)}}},
                        {"depth", write(row.depth)}};
    });
    result["total"] = write(scenes.total);
    return result;
}

JsObject write_observation(const HydraPage<hydra::ScenePrim>& page) {
    return write_hydra_page(page, write_rows(page.rows, [](const hydra::ScenePrim& row) {
                                return JsObject{
                                    {"asset", JsObject{{"path", write(row.path)}, {"type", write(row.type)}}}};
                            }));
}

JsObject write_observation(const HydraPage<hydra::DataSource>& page) {
    return write_hydra_page(page, write_rows(page.rows, [](const hydra::DataSource& row) {
                                return JsObject{{"asset", JsObject{{"name", write(row.name)}}},
                                                {"kind", name(row.kind)}};
                            }));
}

JsObject write_observation(const HydraValue& page) {
    auto result = write_hydra_page(page, write_rows(page.rows, [](const ValueRow& row) {
                                       return JsObject{{"asset", JsObject{{"value", write(row.value)}}},
                                                       {"index", write(row.index)}};
                                   }));
    auto asset = result["asset"].GetJsObject();
    asset["type"] = write(page.type);
    result["asset"] = asset;
    result["array"] = write(page.array);
    result["complete"] = write(page.complete);
    return result;
}

JsObject write_observation(const Flags& flags) {
    JsObject result{{"rows", write_rows(flags.rows, [](const DebugFlag& row) {
                         return JsObject{{"name", write(row.name)},
                                         {"description", write(one_line(row.description))},
                                         {"on", write(row.on)}};
                     })}};
    JsObject asset;
    if (flags.next) {
        auto next = *flags.next;
        asset["next"] = write_members([&](auto&& visit) { flag_query_fields(next, visit); });
    }
    result["asset"] = asset;
    return result;
}

HydraQuery read_hydra_query(const JsObject& arguments) {
    HydraQuery query;
    read_members(arguments, "the query", [&](auto&& visit) { hydra_query_fields(query, visit); });
    return query;
}

FlagQuery read_flag_query(const JsObject& arguments) {
    FlagQuery query;
    read_members(arguments, "the query", [&](auto&& visit) { flag_query_fields(query, visit); });
    return query;
}

PrimQuery read_prim_query(const JsObject& arguments) {
    PrimQuery query;
    read_members(arguments, "the query", [&](auto&& visit) { prim_query_fields(query, visit); });
    return query;
}

std::pair<SdfPath, Page> read_page(const JsObject& arguments) {
    std::pair<SdfPath, Page> result;
    read_members(arguments, "the query", [&](auto&& visit) { page_fields(result.first, result.second, visit); });
    return result;
}

std::pair<std::uint64_t, std::size_t> read_messages_query(const JsObject& arguments) {
    std::pair<std::uint64_t, std::size_t> result{0, 100};
    read_members(arguments, "the query", [&](auto&& visit) {
        visit("after", result.first);
        visit("count", result.second);
    });
    return result;
}

} // namespace kumiusd::automation
