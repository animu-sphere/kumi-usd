#include <automation/command_text.hpp>
#include <automation/json_values.hpp>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::automation {

namespace {

using automation::fields; // Those below would hide it.

// Gives a visitor the name and place of each argument. Both directions use this, so that they agree.
template<class V> void fields(OpenStage& command, V&& visit) {
    visit("path", command.path);
    visit("camera", command.camera);
    visit("payloads", command.payloads);
    visit("mask", command.mask);
}
template<class V> void fields(ReopenStage&, V&&) {}
template<class V> void fields(ReloadLayers&, V&&) {}
template<class V> void fields(LoadPrims& command, V&& visit) {
    visit("paths", command.paths);
    visit("loaded", command.loaded);
}
template<class V> void fields(SetVariant& command, V&& visit) {
    visit("prim", command.prim);
    visit("variant_set", command.variant_set);
    visit("variant", command.variant);
}
template<class V> void fields(SetVisibility& command, V&& visit) {
    visit("paths", command.paths);
    visit("visibility", command.visibility);
}
template<class V> void fields(ResetVisibility&, V&&) {}
template<class V> void fields(ActivatePrims& command, V&& visit) {
    visit("paths", command.paths);
    visit("active", command.active);
}
template<class V> void fields(SetDrawMode& command, V&& visit) {
    visit("paths", command.paths);
    visit("mode", command.mode);
}
template<class V> void fields(ShowGuides& command, V&& visit) {
    visit("paths", command.paths);
    visit("shown", command.shown);
}
template<class V> void fields(SelectPrims& command, V&& visit) {
    visit("paths", command.paths);
    visit("instances", command.instances);
}
template<class V> void fields(SetPickMode& command, V&& visit) { visit("mode", command.mode); }
template<class V> void fields(ShowPrimInfo& command, V&& visit) { visit("shown", command.shown); }
template<class V> void fields(SelectProperty& command, V&& visit) { visit("name", command.name); }
template<class V> void fields(ExpandPrim& command, V&& visit) {
    visit("path", command.path);
    visit("expanded", command.expanded);
}
template<class V> void fields(ExpandToDepth& command, V&& visit) { visit("depth", command.depth); }
template<class V> void fields(SearchPrims& command, V&& visit) { visit("text", command.text); }
template<class V> void fields(UseDisplayNames& command, V&& visit) { visit("on", command.on); }
template<class V> void fields(ShowPrimKinds& command, V&& visit) { fields(command.kinds, visit); }
template<class V> void fields(SliceValue& command, V&& visit) {
    visit("start", command.slice.start);
    visit("stop", command.slice.stop);
    visit("step", command.slice.step);
}
template<class V> void fields(SetTime& command, V&& visit) { visit("time", command.time); }
template<class V> void fields(SetPlaying& command, V&& visit) { visit("playing", command.playing); }
template<class V> void fields(StepTime& command, V&& visit) { visit("frames", command.frames); }
template<class V> void fields(SetPlaybackRange& command, V&& visit) {
    visit("start", command.range.start);
    visit("end", command.range.end);
}
template<class V> void fields(UseCamera& command, V&& visit) { visit("camera", command.camera); }
template<class V> void fields(OrbitCamera& command, V&& visit) {
    visit("left", command.left);
    visit("up", command.up);
}
template<class V> void fields(PanCamera& command, V&& visit) {
    visit("right", command.right);
    visit("up", command.up);
}
template<class V> void fields(ZoomCamera& command, V&& visit) { visit("factor", command.factor); }
template<class V> void fields(FrameSelection&, V&&) {}
template<class V> void fields(ToggleFramedView&, V&&) {}
template<class V> void fields(ResetCamera&, V&&) {}
template<class V> void fields(SetFieldOfView& command, V&& visit) { visit("degrees", command.degrees); }
template<class V> void fields(SetClipping& command, V&& visit) { fields(command.clipping, visit); }
template<class V> void fields(LockAspect& command, V&& visit) { visit("ratio", command.ratio); }
template<class V> void fields(ShowCameraGuides& command, V&& visit) { fields(command.guides, visit); }
template<class V> void fields(SetShading& command, V&& visit) { visit("shading", command.shading); }
template<class V> void fields(SetComplexity& command, V&& visit) { visit("complexity", command.complexity); }
template<class V> void fields(ShowPurposes& command, V&& visit) { fields(command.purposes, visit); }
template<class V> void fields(SetLights& command, V&& visit) { fields(command.lights, visit); }
template<class V> void fields(ShowBoundingBoxes& command, V&& visit) { fields(command.boxes, visit); }
template<class V> void fields(SetBackground& command, V&& visit) { visit("background", command.background); }
template<class V> void fields(ShowHeadsUp& command, V&& visit) { fields(command.heads_up, visit); }
template<class V> void fields(ShowOutput& command, V&& visit) { visit("output", command.output); }
template<class V> void fields(UseRenderer& command, V&& visit) { visit("renderer", command.renderer); }
template<class V> void fields(SetRendererSettings& command, V&& visit) { visit("values", command.values); }
template<class V> void fields(PauseRenderer& command, V&& visit) { visit("paused", command.paused); }
template<class V> void fields(StopRenderer& command, V&& visit) { visit("stopped", command.stopped); }
template<class V> void fields(SetDebugFlag& command, V&& visit) {
    visit("name", command.name);
    visit("on", command.on);
}

template<class C> Command read_as(const JsObject& arguments) {
    C command;
    read_members(arguments, std::string(C::id), [&](auto&& visit) { fields(command, visit); });
    return command;
}

template<std::size_t I = 0> Command read_any(std::string_view id, const JsObject& arguments) {
    if constexpr (I == std::variant_size_v<Command>) {
        fail("There is no command with this ID");
    } else {
        using C = std::variant_alternative_t<I, Command>;
        return id == C::id ? read_as<C>(arguments) : read_any<I + 1>(id, arguments);
    }
}

template<std::size_t... I> std::vector<CommandDescription> describe_all(std::index_sequence<I...>) {
    std::vector<CommandDescription> result;
    const auto add = [&]<class C>(C command) {
        JsObject arguments;
        fields(command, [&](const char* name, auto& value) {
            JsObject argument{{"default", write(value)}};
            if constexpr (std::is_enum_v<std::decay_t<decltype(value)>>) {
                JsArray choices;
                for (const auto* choice : names_of(value)) choices.push_back(JsValue(choice));
                argument["choices"] = choices;
            }
            arguments[name] = argument;
        });
        result.push_back({C::id, C::kind, std::move(arguments)});
    };
    (add(std::variant_alternative_t<I, Command>{}), ...);
    return result;
}

} // namespace

std::vector<CommandDescription> describe_commands() {
    return describe_all(std::make_index_sequence<std::variant_size_v<Command>>());
}

JsObject write_arguments(const Command& command) {
    return std::visit([](auto copy) { return write_members([&](auto&& visit) { fields(copy, visit); }); }, command);
}

Command read_command(std::string_view id, const JsObject& arguments) { return read_any(id, arguments); }

} // namespace kumiusd::automation
