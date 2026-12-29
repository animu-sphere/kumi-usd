// Operates the panels as a person does, with pointer, wheel, key and text events, without a window or GPU.
#include "../workbench/fake_renderer.hpp"
#include <ui/agent_panel.hpp>
#include <ui/camera_frame.hpp>
#include <ui/camera_input.hpp>
#include <ui/camera_panel.hpp>
#include <ui/debug_flags_dialog.hpp>
#include <ui/dispatch.hpp>
#include <ui/heads_up.hpp>
#include <ui/inspector_panel.hpp>
#include <ui/pick_input.hpp>
#include <ui/prim_panel.hpp>
#include <ui/property_panel.hpp>
#include <ui/renderer_dialog.hpp>
#include <ui/scene_panel.hpp>
#include <ui/timeline_panel.hpp>
#include <ui/view_menu.hpp>
#include <kumihimo/default_fonts/font_roles.hpp>
#include <kumihimo/fonts_builtin/builtin_font_shaper.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/debug.h>
#include <pxr/base/vt/array.h>
#include <pxr/imaging/hd/filteringSceneIndex.h>
#include <pxr/imaging/hd/retainedDataSource.h>
#include <pxr/imaging/hd/retainedSceneIndex.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <optional>
#include <random>
#include <source_location>
#include <stdexcept>
#include <thread>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd;
using namespace kumihimo;

namespace {

void check(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) throw std::runtime_error("Check failed at line " + std::to_string(where.line()));
}

std::string view_directory;

authoring::LoadedView load_view(const std::string& name) {
    const auto read = [](std::string_view path) -> std::optional<std::string> {
        std::ifstream file(view_directory + "/" + std::string(path), std::ios::binary);
        if (!file) return {};
        return std::string{std::istreambuf_iterator<char>(file), {}};
    };
    return ui::take(authoring::Runtime::load_view(read(name).value(), name, read));
}

struct Host {
    // Shows the panels side by side, or what `compose` makes.
    explicit Host(std::function<authoring::Element(Host&)> compose = {}) {
        ui::take(default_fonts::register_default_fonts(fonts));
        runtime.emplace(
            authoring::RuntimeOptions{.viewport = {1100, 400}, .text = &fonts, .composes_from_state = true});
        panel.emplace(*runtime, load_view("prims.kumihimo"),
                      [this](workbench::Command command) { requested.push_back(std::move(command)); });
        properties.emplace(*runtime, load_view("properties.kumihimo"),
                           [this](workbench::Command command) { requested.push_back(std::move(command)); });
        inspector.emplace(*runtime, load_view("inspector.kumihimo"),
                          [this](workbench::Command command) { requested.push_back(std::move(command)); });
        timeline.emplace(*runtime, load_view("timeline.kumihimo"),
                         [this](workbench::Command command) { requested.push_back(std::move(command)); });
        camera_frame.emplace(*runtime);
        camera_panel.emplace(*runtime, load_view("camera_panel.kumihimo"),
                             [this](workbench::Command command) { requested.push_back(std::move(command)); });
        view_menu.emplace(
            *runtime, load_view("view_menu.kumihimo"),
            [this](workbench::Command command) { requested.push_back(std::move(command)); },
            [this](ui::ViewMenu::ImageRequest request) { images.push_back(request); },
            [this](authoring::Change& change) { renderer_dialog->open(change, workbench); }, camera_panel->open());
        workbench.use(&renderer);
        renderer_dialog.emplace(*runtime, load_view("renderer_dialog.kumihimo"), renderer,
                                [this](workbench::Command command) { requested.push_back(std::move(command)); });
        debug_flags.emplace(*runtime, load_view("debug_flags.kumihimo"),
                            [this](workbench::Command command) { requested.push_back(std::move(command)); });
        scene.emplace(*runtime, load_view("scene.kumihimo"));
        (void)ui::take(runtime->command(authoring::Command("test.over", "Over").run([](authoring::Change&) {})));
        ui::take(runtime->mount([this, compose] {
            if (compose) return compose(*this);
            const auto part = [](authoring::Element element, const char* id, float width) {
                return authoring::Column({std::move(element)},
                                         {.id = id, .style = {.width = Dimension::points(width)}});
            };
            return authoring::Row({part(panel->compose(), "left", 500), part(properties->compose(), "middle", 300),
                                   part(inspector->compose(), "right", 300)},
                                  {.style = {.height = Dimension::points(400)}});
        }));
    }

    // Executes what the panel asked for, as the application does after every event.
    void settle() {
        for (auto& command : std::exchange(requested, {})) {
            executed.emplace_back(workbench::id(command));
            check((workbench.execute({std::move(command)}).outcome == workbench::Outcome::succeeded) != fails);
        }
        workbench.settle();
        panel->show(workbench);
        check(!panel->show(workbench));
        properties->show(workbench);
        check(!properties->show(workbench));
        inspector->show(workbench);
        check(!inspector->show(workbench));
        timeline->show(workbench);
        check(!timeline->show(workbench));
        view_menu->show(workbench);
        check(!view_menu->show(workbench));
        camera_panel->show(workbench);
        check(!camera_panel->show(workbench));
        if (const auto view = ui::content_box(*runtime, "viewport")) {
            camera_frame->show(workbench, view->size);
            check(!camera_frame->show(workbench, view->size));
        }
        renderer_dialog->show(workbench);
        check(!renderer_dialog->show(workbench));
    }
    void open(const std::string& path) {
        requested.push_back(workbench::OpenStage{path});
        settle();
        executed.clear();
    }
    template<class Event> void send(Event event) {
        const InputEvent input{std::chrono::microseconds(++time), std::move(event)};
        for (const auto& execution : ui::dispatch(*runtime, input).executions)
            check(execution.outcome.status == CommandOutcomeStatus::success);
        settle();
    }
    void key(Key key, Modifiers modifiers = {}) { send(KeyDown{key, modifiers}); }
    void type(const std::string& text) { send(TextInput{text}); }
    Rect box(const std::string& id) const {
        const auto shown = runtime->presentation();
        const auto node = shown.tree.find(id);
        for (const auto& each : shown.layout.boxes)
            if (node && each.node == *node) return each.visible_bounds();
        throw std::runtime_error("The UI has no " + id);
    }
    Point center(const std::string& id) const {
        const auto [origin, size] = box(id);
        check(size.width > 0 && size.height > 0);
        return {origin.x + size.width / 2, origin.y + size.height / 2};
    }
    void click(const std::string& id, Modifiers modifiers = {}) {
        const auto at = center(id);
        send(PointerMove{{1}, at, modifiers});
        send(PointerDown{{1}, at, PointerButton::primary, modifiers});
        send(PointerUp{{1}, at, PointerButton::primary, modifiers});
    }
    // The visible rows from top to bottom, with > before a selected one. Leaves out the stage's root unless it is.
    std::string rows() const {
        std::string result;
        const auto area = box("prims");
        for (const auto& node : runtime->inspection().semantics.nodes) {
            // The rows of the properties have the same role.
            if (node.role != SemanticRole::tree_item || !node.id.value_or("").starts_with("prims-item-")) continue;
            const auto bounds = node.visible_bounds(runtime->presentation().layout);
            if (bounds.size.height <= 0 || bounds.origin.y >= area.origin.y + area.size.height) continue;
            if (node.name == "root" && !node.selected.value_or(false)) continue;
            result += (node.selected.value_or(false) ? ">" : "") + node.name + "\n";
        }
        return result;
    }

    // What the property panel shows for a property.
    std::string value(const std::string& property, std::source_location where = std::source_location::current()) const {
        const auto cell = runtime->semantic(authoring::table_cell_id("properties", property, "value"));
        check(bool(cell), where);
        return cell.value->value.value_or("");
    }
    std::string summary() const { return runtime->semantic("property-summary").value->name; }

    BuiltinFontShaper fonts;
    workbench::Workbench workbench;
    std::optional<authoring::Runtime> runtime;
    std::optional<ui::PrimPanel> panel;
    std::optional<ui::PropertyPanel> properties;
    std::optional<ui::InspectorPanel> inspector;
    std::optional<ui::TimelinePanel> timeline;
    std::optional<ui::ViewMenu> view_menu;
    std::optional<ui::CameraFrame> camera_frame;
    std::optional<ui::CameraPanel> camera_panel;
    std::optional<ui::RendererDialog> renderer_dialog;
    std::optional<ui::DebugFlagsDialog> debug_flags;
    std::optional<ui::ScenePanel> scene;
    FakeRenderer renderer;
    bool fails = false; // What is requested.
    std::vector<ui::ViewMenu::ImageRequest> images;
    std::vector<workbench::Command> requested;
    std::vector<std::string> executed; // IDs, since they were last cleared.
    int time = 0;
};

void browses(const std::string& fixture) {
    Host host;
    host.open(fixture);
    check(host.rows() == "Camera\nWorld\n");
    host.click("prims-toggle-/World");
    check(host.rows() == "Camera\nWorld\nGround\nHidden\nObject\nMaterials\n");
    check(host.workbench.selection().empty() && host.executed == std::vector<std::string>{"prims.expand"});
    check(host.runtime->focused() == "prims-item-/World"); // The arrow keys go on from there.

    host.click("prims-item-/World/Object");
    check(host.workbench.selection() == SdfPathVector{SdfPath("/World/Object")});
    check(host.rows() == "Camera\nWorld\nGround\nHidden\n>Object\nMaterials\n");
    // Control adds and removes a row, and Shift selects a range from the last row that was clicked without it.
    host.click("prims-item-/Camera", {.control = true});
    check(host.rows() == ">Camera\nWorld\nGround\nHidden\n>Object\nMaterials\n");
    host.click("prims-item-/World/Ground", {.shift = true});
    check(host.rows() == ">Camera\n>World\n>Ground\nHidden\nObject\nMaterials\n");
    host.click("prims-item-/World", {.control = true});
    check(host.rows() == ">Camera\nWorld\n>Ground\nHidden\nObject\nMaterials\n");

    // A collapsed branch keeps its selected prims.
    host.click("prims-toggle-/World");
    check(host.rows() == ">Camera\nWorld\n" && host.workbench.selection().size() == 2);

    // The keyboard does the same.
    host.click("prims-item-/World");
    host.key(Key::right);
    host.key(Key::right);
    check(host.runtime->focused() == "prims-item-/World/Ground");
    host.key(Key::down);
    host.key(Key::enter);
    check(host.workbench.selection() == SdfPathVector{SdfPath("/World/Hidden")});
    host.key(Key::down);
    host.key(Key::space, {.control = true});
    check(host.rows() == "Camera\nWorld\nGround\n>Hidden\n>Object\nMaterials\n");
    host.key(Key::up);
    host.key(Key::up);
    host.key(Key::enter, {.shift = true});
    check(host.rows() == "Camera\nWorld\n>Ground\n>Hidden\n>Object\nMaterials\n");
    host.key(Key::left);
    host.key(Key::left);
    check(host.runtime->focused() == "prims-item-/World" && host.rows() == "Camera\nWorld\n");
    host.key(Key::home);
    check(host.runtime->focused() == "prims-item-/");
}

void searches(const std::string& fixture) {
    Host host;
    host.open(fixture);
    host.click("prim-search");
    host.type("o");
    host.type("range");
    check(host.workbench.prim_rows()->search == "orange");
    check(host.rows() == "World\nMaterials\nOrange\n" && host.runtime->semantic("prim-summary"));
    host.key(Key::space); // Belongs to the text, not to a control.
    host.key(Key::backspace);
    check(host.workbench.prim_rows()->search == "orang");
    host.click("prims-item-/World/Materials/Orange");
    check(host.rows() == "World\nMaterials\n>Orange\n");

    // Clearing the search shows the selected prim where it belongs.
    host.executed.clear();
    host.click("prim-search-clear");
    check(host.executed == std::vector<std::string>{"prims.search"});
    check(host.workbench.prim_rows()->search.empty() && !host.runtime->semantic("prim-summary"));
    check(host.rows() == "Camera\nWorld\nGround\nHidden\nObject\nMaterials\nGreen\n>Orange\n");
    check(host.runtime->focused() == "prim-search");
    host.type("camera");
    check(host.rows() == "Camera\n");
    host.key(Key::escape);
    check(host.workbench.prim_rows()->search.empty() && host.runtime->focused() == "prim-search");

    // Another stage starts without a search.
    host.type("camera");
    host.open(fixture);
    check(host.rows() == "Camera\nWorld\n" && host.runtime->semantic("prim-search").value->value == "");
}

void follows_the_stage(const std::string& fixture) {
    Host host;
    host.open(fixture);
    const auto stage = host.workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    host.click("prims-item-/World");
    host.key(Key::right);
    stage->GetPrimAtPath(SdfPath("/World")).SetActive(false);
    host.settle();
    check(host.rows() == "Camera\n>World (inactive)\n");
}

void switches_variants() {
    const auto layer = SdfLayer::CreateAnonymous("variants.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def "Model" (
    variants = {
        string shape = "one"
        string gone = "old"
    }
    prepend variantSets = ["shape", "size"]
) {
    variantSet "shape" = {
        "one" {
            double from_one = 1
        }
        "two" {
            double from_two = 2
        }
    }
    variantSet "size" = {
        "big" {}
    }
}
def "Other" (prepend variantSets = "shape") {
    variantSet "shape" = {
        "one" {}
    }
}
def "Many" (prepend variantSets = ["a", "b", "c", "d", "e", "f", "last"]) {
    variantSet "a" = {
        "one" {}
    }
    variantSet "b" = {
        "one" {}
    }
    variantSet "c" = {
        "one" {}
    }
    variantSet "d" = {
        "one" {}
    }
    variantSet "e" = {
        "one" {}
    }
    variantSet "f" = {
        "one" {}
    }
    variantSet "last" = {
        "one" {}
    }
}
def "Instance" (
    instanceable = true
    references = </Holder>
) {}
def "Holder" {
    def "Inner" (prepend variantSets = "shape") {
        variantSet "shape" = {
        "one" {}
    }
    }
}
)"));
    Host host;
    host.open(layer->GetIdentifier());
    const auto shown = [&](const char* id) { return host.runtime->semantic(id); };
    const auto open = [&](const char* id) { return shown(id).value->expanded.value_or(false); };
    check(!shown("variant-/Model-shape"));
    host.click("prims-item-/Model");
    check(shown("variant-/Model-shape").value->value == "one" &&
          shown("variant-/Model-shape").value->name == "shape variant");
    check(shown("variant-/Model-size").value->value == "(none)");
    check(shown("variant-/Model-gone").value->name == "old (no such variant set)");

    // By pointer. Only one list is open at a time.
    host.executed.clear();
    host.click("variant-/Model-shape");
    check(open("variant-/Model-shape") && shown("variant-/Model-shape-option-two") &&
          !shown("variant-/Model-shape-option-(reset)"));
    host.click("variant-/Model-shape-option-two");
    check(host.executed == std::vector<std::string>{"variant.set"} && !open("variant-/Model-shape"));
    check(shown("variant-/Model-shape").value->value == "two" && host.value("from_two") == "2");

    // By keyboard, back to what the files say. The box keeps the focus.
    check(host.runtime->focused() == "variant-/Model-shape");
    host.key(Key::enter);
    check(open("variant-/Model-shape") && host.runtime->focused() == "variant-/Model-shape-option-two");
    host.key(Key::down);
    check(host.runtime->focused() == "variant-/Model-shape-option-(reset)");
    host.key(Key::enter);
    check(shown("variant-/Model-shape").value->value == "one" && host.value("from_one") == "1");
    host.key(Key::enter);
    host.key(Key::escape);
    check(!open("variant-/Model-shape") && host.executed.size() == 2);

    // They belong to the prim, so a property has none.
    host.click("properties-item-from_one");
    check(host.workbench.property() == "from_one" && !shown("variant-/Model-shape"));
    host.requested.push_back(workbench::SelectProperty{});
    host.settle();
    check(bool(shown("variant-/Model-shape")));

    // Another prim starts with its lists closed.
    host.click("variant-/Model-shape");
    host.workbench.execute({workbench::SelectPrims{{SdfPath("/Other")}}});
    host.settle();
    check(shown("variant-/Other-shape").value->value == "(none)" && !open("variant-/Other-shape") &&
          !shown("variant-/Other-size"));

    // Many sets scroll, and leave room for the metadata.
    const auto scrolls = [&] { return bool(host.runtime->presentation().tree.find("variants-scrollbar")); };
    check(!scrolls());
    host.workbench.execute({workbench::SelectPrims{{SdfPath("/Many")}}});
    host.settle();
    check(scrolls() && host.box("metadata-area").size.height > 100);
    host.send(Scroll{host.center("variants"), {0, 1000}});
    host.click("variant-/Many-last");
    host.click("variant-/Many-last-option-one");
    check(shown("variant-/Many-last").value->value == "one");

    // A prim without any has no room for them.
    host.workbench.execute({workbench::SelectPrims{{SdfPath("/Instance")}}});
    host.settle();
    check(!scrolls() && !shown("variant-/Many-last"));

    // What is in an instance cannot be edited.
    host.workbench.execute({workbench::SelectPrims{{SdfPath("/Instance/Inner")}}});
    host.settle();
    check(!shown("variant-/Instance/Inner-shape").value->enabled);
    host.click("variant-/Instance/Inner-shape");
    check(!open("variant-/Instance/Inner-shape"));
}

void shows_unloaded_prims() {
    const auto layer = SdfLayer::CreateAnonymous("payload.usda");
    check(layer->ImportFromString(
        "#usda 1.0\ndef \"Part\" {\n def \"Child\" {}\n}\ndef \"Prim\" (payload = </Part>) {}\n"));
    Host host;
    host.open(layer->GetIdentifier());
    check(host.rows() == "Part\nPrim\n");
    host.workbench.stage()->Unload(SdfPath("/Prim"));
    host.settle();
    check(host.rows() == "Part\nPrim (unloaded)\n");
}

// The panel changes only the rows that differ. They must be those that it would make anew.
void follows_random_edits() {
    std::mt19937 random(1);
    const auto pick = [&](int count) { return int(random() % unsigned(count)); };
    const auto layer = SdfLayer::CreateAnonymous("edited.usda");
    layer->ImportFromString("#usda 1.0\ndef \"A\" {}\n");
    Host host;
    host.open(layer->GetIdentifier());
    const auto stage = host.workbench.stage();
    const auto name = [&] { return TfToken(std::string(1, char('A' + pick(5)))); };
    const auto path = [&] {
        auto result = SdfPath::AbsoluteRootPath();
        for (int depth = 1 + pick(3); depth > 0; --depth) result = result.AppendChild(name());
        return result;
    };
    for (int round = 0; round < 400; ++round) {
        for (int edits = 1 + pick(3); edits > 0; --edits) {
            const auto prim = stage->GetPrimAtPath(path());
            switch (pick(7)) {
                case 0:
                case 1: {
                    const auto spec = SdfCreatePrimInLayer(layer, path()); // Also below an inactive prim.
                    spec->SetSpecifier(SdfSpecifierDef);
                    spec->SetTypeName(pick(2) ? "Xform" : "Scope");
                    break;
                }
                case 2:
                    if (prim) stage->RemovePrim(prim.GetPath());
                    break;
                case 3:
                    if (prim) prim.SetActive(pick(2) == 0);
                    break;
                case 4: { // Another order.
                    const auto parent = stage->GetPrimAtPath(path());
                    if (parent) parent.SetChildrenReorder({name(), name()});
                    break;
                }
                default: {
                    host.settle();
                    const auto rows = host.workbench.prim_rows();
                    const auto& row = rows->rows[std::size_t(pick(int(rows->rows.size())))];
                    if (row.branch && !row.path.IsAbsoluteRootPath())
                        host.requested.push_back(workbench::ExpandPrim{row.path, !row.expanded});
                    if (row.visibility != workbench::Shown::no_say)
                        host.requested.push_back(workbench::SetVisibility{
                            {row.path}, pick(2) ? workbench::Visibility::invisible : workbench::Visibility::inherited});
                    host.settle();
                }
            }
        }
        host.settle();
        if (round % 4) continue;
        Host anew;
        anew.panel->show(host.workbench);
        for (const auto& row : host.workbench.prim_rows()->rows) {
            const auto toggle = "prims-toggle-" + row.path.GetString();
            for (auto* each : {&host, &anew})
                ui::take(each->runtime->update(
                    [&](authoring::Change& change) { change.reveal_item("prims", row.path.GetString()); }));
            const auto left = host.runtime->semantic("prims-item-" + row.path.GetString());
            const auto right = anew.runtime->semantic("prims-item-" + row.path.GetString());
            check(left && right && left.value->name == right.value->name);
            check(left.value->item_position == right.value->item_position &&
                  left.value->expanded == right.value->expanded);
            for (const auto* column : {"type", "vis", "guides", "draw_mode"}) {
                const auto cell = authoring::table_cell_id("prims", row.path.GetString(), column);
                check(host.runtime->semantic(cell).value->value == anew.runtime->semantic(cell).value->value);
            }
            check(bool(host.runtime->semantic(toggle)) == bool(anew.runtime->semantic(toggle)));
        }
        check(host.runtime->semantic("prims").value->item_count == anew.runtime->semantic("prims").value->item_count);
    }
}

// Every prim is reachable in a large stage, and only the rows near the visible ones are made.
void shows_many_prims() {
    constexpr int count = 20000;
    const auto layer = SdfLayer::CreateAnonymous("many.usda");
    {
        SdfChangeBlock block;
        for (int i = 0; i < count; ++i)
            SdfCreatePrimInLayer(layer, SdfPath("/Group/Prim" + std::to_string(i)))->SetSpecifier(SdfSpecifierDef);
        layer->GetPrimAtPath(SdfPath("/Group"))->SetSpecifier(SdfSpecifierDef);
    }
    Host host;
    host.open(layer->GetIdentifier());
    host.click("prims-toggle-/Group");
    check(host.workbench.prim_rows()->rows.size() == count + 2);
    check(host.runtime->semantic("prims").value->item_count == std::uint64_t(count + 2));
    check(host.runtime->inspection().semantics.nodes.size() < 250);
    check(host.rows().starts_with("Group\nPrim0\nPrim1\n"));

    host.send(Scroll{host.center("prims"), {0, 480}});
    check(!host.rows().starts_with("Group\n") && host.rows().find("Prim20\n") != std::string::npos);
    host.click("prims-item-/Group/Prim20");
    host.key(Key::end);
    check(host.rows().ends_with("Prim" + std::to_string(count - 1) + "\n"));
    // Something else selects a prim that is out of view.
    host.requested.push_back(workbench::SelectPrims{{SdfPath("/Group/Prim9000")}});
    host.settle();
    check(host.rows().find(">Prim9000\n") != std::string::npos);
}

// Kumihimo limits the depth of a tree. A deeper stage must not stop the application.
void survives_deep_stages() {
    const auto layer = SdfLayer::CreateAnonymous("deep.usda");
    SdfPath path = SdfPath::AbsoluteRootPath();
    for (int i = 0; i < 300; ++i) {
        path = path.AppendChild(TfToken("P" + std::to_string(i)));
        SdfCreatePrimInLayer(layer, path)->SetSpecifier(SdfSpecifierDef);
    }
    Host host;
    host.open(layer->GetIdentifier());
    host.requested.push_back(workbench::SelectPrims{{path}});
    host.settle();
    check(host.workbench.prim_rows()->rows.size() == 301);
    check(host.runtime->semantic("prims").value->item_count == std::uint64_t(max_tree_depth));
    // The deepest prim that the tree has room for is shown when it is selected.
    while (path.GetPathElementCount() >= max_tree_depth) path = path.GetParentPath();
    host.requested.push_back(workbench::SelectPrims{{path}});
    host.settle();
    check(host.rows().ends_with(">P" + std::to_string(max_tree_depth - 2) + "\n"));
}

void inspects(const std::string& fixture) {
    Host host;
    host.settle();
    check(host.summary() == "No prim selected");
    host.open(fixture);
    host.click("prims-toggle-/World");
    host.click("prims-item-/World/Object");
    check(host.summary() == "/World/Object" && host.value("doubleSided") == "false");
    ui::take(
        host.runtime->update([](authoring::Change& change) { change.reveal_item("properties", "faceVertexIndices"); }));
    check(host.value("faceVertexIndices") == "int[4]: [0, 1, 2, 3]");
    const auto select = [&](std::vector<const char*> paths) {
        workbench::SelectPrims command;
        for (const auto* path : paths) command.paths.emplace_back(path);
        host.requested.push_back(std::move(command));
        host.settle();
    };

    // The wheel scrolls to the last ones, the headers stay, and another prim starts at the top.
    const auto header = host.box("properties-header");
    check(header.size.height > 20);
    const auto offset = [&] { return host.runtime->scroll("properties")->geometry.offset.y; };
    // Heights of rows that were never shown are estimates, so one turn can stop short of the end.
    for (int i = 0; i < 3; ++i) host.send(Scroll{host.center("properties"), {0, 5000}});
    check(offset() > 0 && host.box("properties-header") == header);
    check(host.value("xformOp:translate") == "(-0.5, 0, 0)");
    const auto before = offset();
    host.requested.push_back(workbench::SetTime{48});
    host.settle();
    check(host.value("xformOp:translate") == "(0.5, 0, 0)" && offset() == before);
    select({"/World/Materials/Green"});
    check(offset() == 0 && host.summary() == "/World/Materials/Green");
    check(host.value("outputs:surface") == "connected to /World/Materials/Green/Surface.outputs:surface");
    check(host.value("outputs:volume") == "(no value)");

    // Also when the prims have properties in common.
    select({"/World"});
    check(host.value("proxyPrim") == "(no targets)");
    select({"/World/Object"});
    check(offset() == 0 && host.value("accelerations") == "(no value)");

    select({"/World/Ground", "/World/Object"});
    check(host.summary() == "2 prims selected" && !host.runtime->semantic("properties-item-doubleSided"));
}

// The tabs beside the properties show the selected prim, or the one property that is selected.
void explains_the_selection(const std::string& fixture) {
    Host host;
    host.open(fixture);
    const auto shown = [&](const std::string& id) { return bool(host.runtime->semantic(id)); };
    const auto cell = [&](const char* table, int row, const char* column) {
        const auto found = host.runtime->semantic(authoring::table_cell_id(table, std::to_string(row), column));
        return found ? found.value->value.value_or("") : "(no such cell)";
    };
    const auto select = [&](const char* path) {
        host.requested.push_back(workbench::SelectPrims{{SdfPath(path)}});
        host.settle();
    };
    using Ids = std::vector<std::string>;
    check(shown("metadata") && !shown("layers") && !shown("composition"));
    select("/World/Object");
    check(cell("metadata", 0, "name") == "[object type]" && cell("metadata", 0, "value") == "Prim");
    check(cell("metadata", 5, "name") == "typeName" && cell("metadata", 5, "value") == "Mesh");

    // A property is selected by pointer and by keyboard, and another prim ends that.
    host.executed.clear();
    host.click("properties-item-doubleSided");
    check(host.executed == Ids{"property.select"} && host.workbench.property() == "doubleSided");
    check(host.runtime->semantic("properties-item-doubleSided").value->selected == true);
    check(cell("metadata", 0, "value") == "Attribute" && cell("metadata", 1, "value") == "/World/Object.doubleSided");
    host.key(Key::up);
    host.key(Key::enter);
    check(!host.workbench.property().empty() && host.workbench.property() < "doubleSided");
    check(cell("metadata", 1, "value") == "/World/Object." + host.workbench.property());
    select("/World/Ground");
    check(host.workbench.property().empty() && cell("metadata", 2, "value") == "/World/Ground");

    // Only the tab that is open has its rows, and shows what was selected meanwhile.
    host.click("inspector-tab-layers");
    check(!shown("metadata") && cell("layers", 0, "path") == "/World/Ground");
    select("/World/Object");
    check(cell("layers", 0, "layer") == "flat_shapes.usda" && cell("layers", 0, "path") == "/World/Object");
    check(cell("layers", 0, "value").find("typeName: Mesh") != std::string::npos);
    check(cell("layers", 0, "offset") == "(no such cell)"); // Its time is the stage's.
    host.requested.push_back(workbench::SelectProperty{"xformOp:translate"});
    host.settle();
    check(cell("layers", 0, "value") == "2 time samples");

    host.click("inspector-tab-composition");
    check(cell("composition", 0, "layer") == "flat_shapes.usda" && cell("composition", 0, "arc") == "root");
    check(cell("composition", 0, "path") == "/World/Object" && cell("composition", 0, "opinion") == "yes");
    host.key(Key::home); // The tab has the focus.
    check(shown("value"));
    host.key(Key::right);
    check(shown("metadata") && cell("metadata", 1, "value") == "/World/Object.xformOp:translate");

    // The stage's root has the layers of the whole stage. A longer list scrolls, and another object starts at the top.
    const auto layer = SdfLayer::CreateAnonymous("layers.usda");
    SdfCreatePrimInLayer(layer, SdfPath("/Prim"))->SetSpecifier(SdfSpecifierDef);
    std::vector<SdfLayerRefPtr> sublayers;
    for (int i = 0; i < 40; ++i) {
        sublayers.push_back(SdfLayer::CreateAnonymous("sub.usda"));
        layer->InsertSubLayerPath(sublayers.back()->GetIdentifier());
    }
    layer->SetSubLayerOffset(SdfLayerOffset(10), 0);
    host.open(layer->GetIdentifier());
    host.click("inspector-tab-layers");
    host.click("prims-item-/");
    check(host.rows() == ">root\nPrim\n" && cell("layers", 0, "layer") == "~session~");
    check(cell("layers", 2, "layer") == "    sub.usda" && cell("layers", 2, "offset") == "10, 1");
    check(cell("layers", 2, "path") == "(no such cell)");
    host.send(Scroll{host.center("layers"), {0, 500}});
    const auto offset = [&] { return host.runtime->scroll("layers")->geometry.offset.y; };
    check(offset() > 0);
    select("/Prim");
    check(offset() == 0 && cell("layers", 0, "path") == "/Prim");
}

// The first tab has the whole value of the selected property.
void shows_values() {
    const auto layer = SdfLayer::CreateAnonymous("values.usda");
    check(layer->ImportFromString(R"(#usda 1.0
(
    endTimeCode = 40
)
def "Prim" {
    int[] a_list = []
    double b_curve.spline = {
        5: 1; post curve (1, 0.5),
        15: 6; pre (2, 0),
    }
    string c_text = "one\ntwo"
    rel d_targets = </Prim>
}
)"));
    layer->GetAttributeAtPath(SdfPath("/Prim.a_list"))->SetDefaultValue(VtValue(VtIntArray(20000, 7)));
    Host host;
    host.open(layer->GetIdentifier());
    const auto name = [&](const char* id) {
        const auto shown = host.runtime->semantic(id);
        return shown ? shown.value->name : "(not shown)";
    };
    const auto cell = [&](int row, const char* column) {
        const auto found = host.runtime->semantic(authoring::table_cell_id("value", std::to_string(row), column));
        return found ? found.value->value.value_or("") : "(no such cell)";
    };
    host.click("inspector-tab-value");
    check(name("value-summary") == "No property selected");
    host.click("prims-item-/Prim");
    check(name("value-summary") == "No property selected" && name("value-slice") == "(not shown)");

    // An array, of which a slice chooses the elements. Only the rows near the visible ones are made.
    host.click("properties-item-a_list");
    check(name("value-summary") == "a_list: int[], 20000 elements" && cell(1, "index") == "1" &&
          cell(1, "value") == "7");
    check(name("value-note").starts_with("The first 5000 of 20000 elements"));
    check(host.runtime->inspection().semantics.nodes.size() < 300);
    host.send(Scroll{host.center("value"), {0, 500}});
    const auto offset = [&] { return host.runtime->scroll("value")->geometry.offset.y; };
    check(offset() > 0);
    host.executed.clear();
    host.click("value-slice");
    host.type("-2");
    host.type(":x"); // Not a slice, so the last one stays.
    check(host.workbench.value_slice() == workbench::ValueSlice{.stop = -2});
    check(host.executed == std::vector<std::string>{"value.slice"} && offset() == 0);
    host.key(Key::backspace);
    check(host.runtime->semantic("value-slice").value->value == "-2:" && cell(0, "index") == "19998");
    check(cell(2, "index") == "(no such cell)" && name("value-note") == "(not shown)");

    // A spline has a curve and its knots, and the next property starts without a slice.
    host.click("properties-item-b_curve");
    check(host.workbench.value_slice() == workbench::ValueSlice{} && name("value-slice") == "(not shown)");
    check(name("value-summary") == "b_curve: double spline, 2 knots, held before, held after");
    check(name("curve") == "Time 0 to 40" && host.box("curve-area").size.height == 80);
    check(cell(0, "time") == "5" && cell(0, "value") == "1" && cell(0, "after") == "width 1, slope 0.5");
    check(cell(1, "interpolation") == "held" && cell(1, "before") == "width 2, slope 0");
    host.requested.push_back(workbench::SetTime{20});
    host.settle();
    host.requested.push_back(workbench::SetTime{-5}); // Outside the curve.
    host.settle();

    host.click("properties-item-c_text");
    check(cell(0, "value") == "one" && cell(1, "value") == "two" && cell(0, "index") == "(no such cell)");
    check(name("curve") == "(not shown)" && name("value-summary") == "c_text: string");
    host.click("properties-item-d_targets");
    check(cell(0, "value") == "/Prim" && name("value-summary") == "d_targets: 1 target");
    host.click("properties-item-a_list");
    check(host.runtime->semantic("value-slice").value->value == "" && cell(0, "index") == "0");
}

// The tree says what kind a prim is of, and its type.
void shows_kinds_of_prims() {
    const auto layer = SdfLayer::CreateAnonymous("kinds.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Shown" {}
class Xform "Class" {}
over "Over" {}
)"));
    Host host;
    host.open(layer->GetIdentifier());
    check(host.rows() == "Shown\n");
    check(host.runtime->semantic(authoring::table_cell_id("prims", "/Shown", "type")).value->value == "Xform");
    const auto header = host.box("prims-header");
    check(header.size.height > 20 && header.origin.y == host.box("prims").origin.y);
    host.requested.push_back(workbench::ShowPrimKinds{{.undefined = true, .abstract = true}});
    host.settle();
    check(host.rows() == "Shown\nClass (abstract)\nOver (undefined)\n");
    // A display name replaces the name while they are used.
    host.workbench.stage()->GetPrimAtPath(SdfPath("/Over")).SetDisplayName("\u6249 1");
    host.settle();
    check(host.rows() == "Shown\nClass (abstract)\n\u6249 1 (undefined)\n");
    host.requested.push_back(workbench::UseDisplayNames{false});
    host.settle();
    check(host.rows() == "Shown\nClass (abstract)\nOver (undefined)\n");
}

// The columns after the type are usdview's. A press on V or I changes it, and does not select the prim.
void toggles_visibility() {
    const auto layer = SdfLayer::CreateAnonymous("columns.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "Set" (kind = "component") {
    def Camera "Eye" {}
    def Material "Look" {}
}
def Xform "Source" {
    def Cube "Part" {}
}
def Xform "Instance" (instanceable = true; references = </Source>) {}
)"));
    Host host;
    host.open(layer->GetIdentifier());
    host.requested.push_back(workbench::ExpandPrim{SdfPath("/Set")});
    host.requested.push_back(workbench::ExpandPrim{SdfPath("/Instance")});
    host.settle();
    host.executed.clear();
    const auto id = [](const char* prim, const char* column) {
        return authoring::table_cell_id("prims", prim, column);
    };
    const auto cell = [&](const char* prim, const char* column) {
        return host.runtime->semantic(id(prim, column)).value->value.value_or("");
    };
    check(cell("/Set", "vis") == "V" && cell("/Set", "guides").empty() && cell("/Set", "draw_mode") == "default");
    check(cell("/Set/Eye", "vis") == "V" && cell("/Set/Eye", "guides") == "I" && cell("/Set/Look", "vis").empty());

    const auto row = host.box("prims-item-/Set/Eye");
    host.click(id("/Set", "vis"));
    check(host.box("prims-item-/Set/Eye") == row); // Dimming moves nothing.
    check(host.executed == std::vector<std::string>{"prims.visibility"} && host.workbench.selection().empty());
    check(cell("/Set", "vis") == "I" && cell("/Set/Eye", "vis") == "V");
    // What an ancestor hides can be changed too.
    host.click(id("/Set/Eye", "vis"));
    check(cell("/Set/Eye", "vis") == "I");
    host.click(id("/Set/Eye", "guides"));
    check(cell("/Set/Eye", "guides") == "V" && host.executed.back() == "prims.guides");
    host.click(id("/Set", "vis"));
    host.click(id("/Set/Eye", "vis"));
    check(cell("/Set", "vis") == "V" && cell("/Set/Eye", "vis") == "V");
    host.click(id("/Set/Eye", "guides"));
    check(cell("/Set/Eye", "guides") == "I");

    // A selected prim takes the others along, and another one does not.
    host.click("prims-item-/Set/Eye");
    host.click("prims-item-/Source", {.control = true});
    host.click(id("/Source", "vis"));
    check(cell("/Source", "vis") == "I" && cell("/Set/Eye", "vis") == "I" && cell("/Set", "vis") == "V");
    host.click(id("/Set", "vis"));
    check(cell("/Set", "vis") == "I" && cell("/Source", "vis") == "I" && host.workbench.selection().size() == 2);

    // A prim in an instance cannot be edited, so a press selects it.
    host.executed.clear();
    host.click(id("/Instance/Part", "vis"));
    check(host.executed == std::vector<std::string>{"selection.set"} && cell("/Instance/Part", "vis") == "V");
}

// A press on a draw mode opens a menu with the others.
void chooses_draw_modes() {
    const auto layer = SdfLayer::CreateAnonymous("modes.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "A" (kind = "component") {}
def Xform "B" (kind = "component") {}
def Xform "Plain" {}
)"));
    Host host;
    host.open(layer->GetIdentifier());
    const auto id = [](const char* prim) { return authoring::table_cell_id("prims", prim, "draw_mode"); };
    const auto mode = [&](const char* prim) { return host.runtime->semantic(id(prim)).value->value.value_or(""); };
    const auto item = [&](const char* key) { return host.runtime->semantic(std::string("draw-modes-item-") + key); };
    check(mode("/A") == "default" && mode("/Plain").empty() && !item("cards"));
    host.click(id("/A"));
    check(host.executed.empty() && host.workbench.selection().empty());
    check(item("default").value->selected == true && item("cards").value->selected == false);
    check(host.box("draw-modes-item-default").origin.y > host.box(id("/A")).origin.y);
    host.click("draw-modes-item-clear"); // There is nothing to clear.
    check(host.executed.empty());
    host.click("draw-modes-item-cards");
    check(mode("/A") == "cards" && mode("/B") == "default" && !item("cards"));
    check(host.executed == std::vector<std::string>{"prims.draw_mode"} && host.workbench.selection().empty());

    // By key, and Escape changes nothing.
    host.click(id("/A"));
    check(item("cards").value->selected == true);
    host.key(Key::escape);
    check(!item("cards") && mode("/A") == "cards" && host.executed.size() == 1);
    host.click(id("/A"));
    host.key(Key::down);
    host.key(Key::down);
    host.key(Key::enter);
    check(mode("/A") == "bounds" && !item("cards"));

    // A selected prim takes the others along.
    host.click("prims-item-/A");
    host.click("prims-item-/B", {.control = true});
    host.click(id("/B"));
    host.click("draw-modes-item-origin");
    check(mode("/A") == "origin" && mode("/B") == "origin");
    host.click(id("/A"));
    host.click("draw-modes-item-clear");
    check(mode("/A") == "default" && mode("/B") == "default");

    // An open menu follows the stage, and closes when its prim goes.
    host.click(id("/A"));
    host.requested.push_back(workbench::SetDrawMode{{SdfPath("/A")}, workbench::ModelDrawMode::bounds});
    host.settle();
    check(item("bounds").value->selected == true);
    host.requested.push_back(workbench::ActivatePrims{{SdfPath("/A")}, false});
    host.settle();
    check(!item("bounds") && mode("/A").empty());
}

// The tree is as wide as its names need, and moves sideways where there is less room.
void scrolls_sideways() {
    const auto layer = SdfLayer::CreateAnonymous("wide.usda");
    const SdfPath deep("/Group/A_name_that_needs_a_lot_of_room/Another_name_that_needs_a_lot_of_room/Leaf");
    SdfCreatePrimInLayer(layer, deep);
    for (auto path = deep; !path.IsAbsoluteRootPath(); path = path.GetParentPath())
        layer->GetPrimAtPath(path)->SetSpecifier(SdfSpecifierDef);
    for (int i = 0; i < 40; ++i)
        SdfCreatePrimInLayer(layer, SdfPath("/P" + std::to_string(i)))->SetSpecifier(SdfSpecifierDef);
    Host host;
    host.open(layer->GetIdentifier());
    const auto offset = [&] { return host.runtime->scroll("prims-columns").value().geometry.offset.x; };
    const auto area = host.box("prims-columns");
    check(host.box("prims").size.width == area.size.width); // Short names leave nothing to scroll.
    host.send(Scroll{host.center("prims"), {48, 0}});
    check(offset() == 0);

    const auto height = host.box("prims-item-/Group").size.height;
    host.requested.push_back(workbench::SelectPrims{{deep}});
    host.settle();
    check(offset() == 0 && host.box("prims-item-" + deep.GetParentPath().GetString()).size.height == height);
    host.send(Scroll{host.center("prims"), {48, 0}});
    check(offset() == 48);
    host.click("prims-item-/Group");
    // Neither a press nor a key moves it back.
    host.key(Key::down);
    host.key(Key::enter);
    check(offset() == 48 && host.workbench.selection() == SdfPathVector{deep.GetParentPath().GetParentPath()});
    // The rows still scroll, below the header.
    const auto header = host.box("prims-header").origin.y;
    host.send(Scroll{host.center("prims"), {0, 480}});
    check(offset() == 48 && !host.rows().starts_with("Group\n") && host.box("prims-header").origin.y == header);
    // The thumb moves it to the end, where the last column is.
    const auto from = host.center("prims-columns-scrollbar-thumb");
    host.send(PointerDown{{1}, from, PointerButton::primary, {}});
    host.send(PointerMove{{1}, {from.x + 1000, from.y}, {}});
    host.send(PointerUp{{1}, {from.x + 1000, from.y}, PointerButton::primary, {}});
    const auto last = host.box("prims-column-draw_mode");
    check(offset() > 48 && last.origin.x + last.size.width == area.origin.x + area.size.width &&
          last.size.width == 100);
    // It returns when the long names are gone.
    host.requested.push_back(workbench::SearchPrims{"P1"});
    host.settle();
    check(offset() == 0);
}

// A person drags the borders of the headers, and long texts do not make rows higher.
void resizes_columns() {
    const auto layer = SdfLayer::CreateAnonymous("resize.usda");
    check(layer->ImportFromString(R"(#usda 1.0
def Xform "A_name_that_takes_more_than_the_least_room" {}
def DistantLight "Sun" {}
)"));
    Host host;
    host.open(layer->GetIdentifier());
    const auto width = [&](const std::string& id) { // Also of what is scrolled out of view.
        const auto shown = host.runtime->presentation();
        const auto node = shown.tree.find(id).value();
        return std::ranges::find(shown.layout.boxes, node, &LayoutBox::node)->border_box.size.width;
    };
    const auto drag = [&](const char* id, float distance) {
        const auto from = host.center(id);
        check(ui::resizes_column(*host.runtime, from));
        host.send(PointerDown{{1}, from, PointerButton::primary, {}});
        host.send(PointerMove{{1}, {from.x + distance, from.y}, {}});
        check(ui::resizes_column(*host.runtime, {from.x + distance, from.y + 100})); // Until the release.
        host.send(PointerUp{{1}, {from.x + distance, from.y}, PointerButton::primary, {}});
    };
    check(!ui::resizes_column(*host.runtime, host.center("prims-item-/Sun")));
    const auto row = host.box("prims-item-/Sun").size.height;
    const auto pane = width("prims-columns"), type = width("prims-column-type");
    check(width("prims") > pane); // The name needs more than the pane has.
    const auto names = width("prims-column-name"), table = width("prims");

    host.send(Scroll{host.center("prims"), {1000, 0}});
    // The names keep their width while another column grows, and the table grows instead.
    drag("prims-resize-type", 60);
    check(width("prims-column-type") == type + 60 && width("prims-column-name") == names);
    check(width("prims") == table + 60);
    drag("prims-resize-type", -120);
    check(width("prims-column-type") == type - 60 && host.box("prims-item-/Sun").size.height == row);
    // Narrower names bring the other columns into view, and the table still fills the pane.
    drag("prims-resize-name", -names);
    check(width("prims-column-name") < 30 && width("prims") == pane);
    check(host.executed.empty() && host.workbench.selection().empty());
    // Other rows leave what a person chose.
    host.requested.push_back(workbench::SearchPrims{"Sun"});
    host.settle();
    check(width("prims-column-name") < 30 && width("prims-column-type") == type - 60);

    host.requested.push_back(workbench::SelectPrims{{SdfPath("/Sun")}});
    host.settle();
    const auto property = width("properties-column-name");
    drag("properties-resize-name", 30);
    check(width("properties-column-name") == property + 30);
    drag("metadata-resize-name", -20);
}

// Only the rows near the visible ones are made, and any text in a value is only shown.
void shows_many_properties() {
    const auto layer = SdfLayer::CreateAnonymous("properties.usda");
    layer->ImportFromString("#usda 1.0\ndef \"Many\" {}\n");
    Host host;
    host.open(layer->GetIdentifier());
    const auto prim = host.workbench.stage()->GetPrimAtPath(SdfPath("/Many"));
    {
        SdfChangeBlock block;
        for (int i = 0; i < 5000; ++i) {
            const auto name = "p" + std::to_string(10000 + i);
            SdfCreatePrimAttributeInLayer(layer, SdfPath("/Many." + name), SdfValueTypeNames->String,
                                          SdfVariabilityVarying, true);
            layer->GetAttributeAtPath(SdfPath("/Many." + name))->SetDefaultValue(VtValue(std::string(300, 'x')));
        }
    }
    prim.GetAttribute(TfToken("p10000")).Set(std::string("\xff{summary}\n\t\x01"));
    host.click("prims-item-/Many");
    check(host.workbench.property_rows()->rows.size() == 5000);
    check(host.value("p10000") == "\xef\xbf\xbd{summary}   ");
    check(host.runtime->inspection().semantics.nodes.size() < 300);
    // A long value wraps inside its cell.
    const auto cell = host.box(authoring::table_cell_id("properties", "p10001", "value"));
    const auto table = host.box("properties");
    check(cell.size.height > 40 && cell.origin.x + cell.size.width <= table.origin.x + table.size.width + 0.5f);
    ui::take(host.runtime->update([](authoring::Change& change) { change.reveal_item("properties", "p14999"); }));
    check(bool(host.runtime->semantic("properties-item-p14999")));
}

// The mouse moves the camera over the scene only, and a drag goes on wherever the pointer goes.
// While the window leaves the prim tree out, the panel keeps up, and shows the selected prim when it returns.
void waits_out_of_the_window() {
    const auto layer = SdfLayer::CreateAnonymous("many.usda");
    for (int i = 0; i < 200; ++i) SdfCreatePrimInLayer(layer, SdfPath("/P" + std::to_string(i)));
    for (const auto& prim : layer->GetRootPrims()) prim->SetSpecifier(SdfSpecifierDef);
    std::optional<Signal<bool>> shown;
    Host host([&](Host& self) {
        if (!shown) shown = self.runtime->state("shown", true);
        std::vector<authoring::Element> parts;
        if (shown->read()) parts.push_back(self.panel->compose());
        return authoring::Column(std::move(parts), {.style = {.height = Dimension::points(400)}});
    });
    const auto show = [&](bool now) {
        (void)ui::take(host.runtime->update([&](authoring::Change& change) { change.set(*shown, now); }));
        host.settle();
    };
    host.open(layer->GetIdentifier());
    const std::string row = "prims-item-/P150";
    check(!host.runtime->semantic(row));
    show(false);
    host.requested.push_back(workbench::SelectPrims{{SdfPath("/P150")}});
    host.settle();
    host.requested.push_back(workbench::SearchPrims{"P1"});
    host.settle();
    host.requested.push_back(workbench::SearchPrims{""});
    host.settle();
    check(!host.runtime->semantic("prims"));
    show(true);
    check(bool(host.runtime->semantic(row)));
}

void moves_the_camera(const std::string& fixture) {
    // The panels on the left, and on the right a scene of 300 x 400 with a caption and a control over it.
    Host host([](Host& self) {
        const auto half = [](authoring::Element element) {
            return authoring::Column({std::move(element)}, {.style = {.height = Dimension::points(200)}});
        };
        auto scene = authoring::ExternalTextureView(
            "Viewport", "viewport",
            {authoring::Text("caption", {.id = "caption",
                                         .style = {.stack_horizontal = Align::start, .stack_vertical = Align::start},
                                         .pointer_through = true}),
             authoring::Button(
                 "Over", "test.over",
                 {.node = {.id = "over", .style = {.stack_horizontal = Align::end, .stack_vertical = Align::end}}})},
            {.node = {.id = "viewport", .style = {.width = Dimension::points(300)}, .pointer_through = true}});
        return authoring::Row({authoring::Column({half(self.panel->compose()), half(self.properties->compose())},
                                                 {.id = "left", .style = {.width = Dimension::points(500)}}),
                               std::move(scene)},
                              {.style = {.height = Dimension::points(400)}, .pointer_through = true});
    });
    const auto submit = [&](workbench::Command command) { host.requested.push_back(std::move(command)); };
    ui::CameraInput camera(*host.runtime, "viewport", submit);
    host.open(fixture);
    const auto send = [&](auto event) {
        const InputEvent input{std::chrono::microseconds(++host.time), std::move(event)};
        camera.handle(input, ui::dispatch(*host.runtime, input), host.workbench);
        host.settle();
    };
    const auto executed = [&] { return std::exchange(host.executed, {}); };
    using Ids = std::vector<std::string>;
    const auto position = [&] { return host.workbench.camera().GetTransform().ExtractTranslation(); };
    constexpr Modifiers alt{.alt = true}, both{.control = true, .alt = true};
    const Point middle{650, 200};
    const auto drag = [&](PointerButton button, Modifiers modifiers, Point from, Point to) {
        send(PointerDown{{1}, from, button, modifiers});
        send(PointerMove{{1}, to, modifiers});
        send(PointerUp{{1}, to, button, modifiers});
        send(PointerMove{{1}, from, modifiers}); // Not part of the drag any more.
        return executed();
    };

    const auto start = position();
    check(drag(PointerButton::primary, alt, middle, {690, 180}) == Ids{"camera.orbit"});
    check(position()[0] < start[0] && position()[1] < start[1]); // 10 degrees left and 5 down.
    host.requested.push_back(workbench::ResetCamera{});
    host.settle();
    executed();
    // The scene follows a pan: 100 of 400 units are a quarter of the height, but the view is fitted to the width.
    const auto height = host.workbench.view_height(300. / 400);
    check(height > host.workbench.view_height(1));
    for (const auto& [button, modifiers] : {std::pair{PointerButton::middle, alt}, {PointerButton::primary, both}}) {
        const auto before = position();
        check(drag(button, modifiers, middle, {650, 300}) == Ids{"camera.pan"});
        check(std::abs(position()[1] - before[1] - height / 4) < 1e-4 && std::abs(position()[0] - before[0]) < 1e-9);
    }
    // A drag may leave the scene, and only its own button ends it.
    const auto size = host.workbench.view_height(1);
    send(PointerDown{{1}, middle, PointerButton::secondary, alt});
    send(PointerDown{{1}, middle, PointerButton::primary, alt});
    send(PointerUp{{1}, middle, PointerButton::primary, alt});
    send(PointerMove{{1}, {100, 200}, {}});
    check(executed() == Ids{"camera.zoom"} && host.workbench.view_height(1) > size);
    send(PointerCancel{{1}});
    send(PointerMove{{1}, middle, {}});
    check(executed().empty());

    // Without Alt, from outside the scene and on a control over it, a press is not the camera's. A caption is no control.
    check(drag(PointerButton::primary, {}, middle, {690, 180}).empty());
    check(drag(PointerButton::middle, alt, {200, 390}, middle).empty());
    check(drag(PointerButton::middle, alt, host.center("over"), middle).empty());
    check(drag(PointerButton::middle, alt, host.center("caption"), middle) == Ids{"camera.pan"});

    const auto distance = host.workbench.view_height(1);
    send(Scroll{middle, {0, -48}});
    check(executed() == Ids{"camera.zoom"} && std::abs(host.workbench.view_height(1) - distance * 0.88) < 1e-6);
    send(Scroll{{200, 200}, {0, -48}});
    send(Scroll{middle, {48, 0}});
    check(executed().empty());

    // F frames the selection, also from the tree, but types into the search.
    host.click("prims-item-/World");
    executed();
    send(KeyDown{Key::f});
    send(KeyDown{Key::f, {}, true});
    send(KeyDown{Key::f, {.control = true}});
    check(executed() == Ids{"camera.frame"});
    // J returns from it, and does nothing without a view to return to.
    send(KeyDown{Key::j});
    send(KeyDown{Key::j, {}, true});
    send(KeyDown{Key::j, {.control = true}});
    check(executed() == Ids{"camera.toggle_framed"});
    host.open(fixture);
    send(KeyDown{Key::j});
    check(executed().empty());
    send(KeyDown{Key::f});
    executed();
    host.click("prim-search");
    send(KeyDown{Key::f});
    send(KeyDown{Key::j});
    check(executed().empty());
}

// The panel lies over the scene, which can still be used, and its fields follow the camera.
void adjusts_the_free_camera(const std::string& fixture) {
    Host host([](Host& self) {
        auto scene = authoring::ExternalTextureView(
            "Viewport", "viewport", {self.camera_frame->compose(), self.camera_panel->compose()},
            {.node = {
                 .id = "viewport", .style = {.width = Dimension::points(600), .grow = 1.f}, .pointer_through = true}});
        return authoring::Column({self.view_menu->compose(), std::move(scene)},
                                 {.style = {.height = Dimension::points(400)}, .pointer_through = true});
    });
    ui::CameraInput camera(*host.runtime, "viewport",
                           [&](workbench::Command command) { host.requested.push_back(std::move(command)); });
    host.open(fixture);
    const auto executed = [&] { return std::exchange(host.executed, {}); };
    using Ids = std::vector<std::string>;
    const auto text = [&](const std::string& id) { return ui::take(host.runtime->semantic(id)).value.value_or(""); };
    const auto checked = [&](const std::string& id) {
        return ui::take(host.runtime->semantic(id)).selected.value_or(false);
    };
    const auto type = [&](const std::string& id, const std::string& typed) {
        host.click(id);
        host.key(Key::a, {.control = true});
        host.type(typed);
    };
    const auto choose = [&](const std::string& item) {
        host.click("view-menus-camera");
        host.click("view-menus-camera-menu-item-" + item);
    };
    const auto wheel = [&](Point at) {
        const InputEvent input{std::chrono::microseconds(++host.time), Scroll{at, {0, -48}}};
        camera.handle(input, ui::dispatch(*host.runtime, input), host.workbench);
        host.settle();
    };
    const auto& clipping = [&]() -> const workbench::Clipping& { return host.workbench.display().clipping; };
    const auto planes = [&] { return host.workbench.camera().GetClippingRange(); };

    check(!host.runtime->semantic("camera-panel-close"));
    choose("adjust");
    check(host.camera_panel->open().read() && executed().empty());
    check(text("camera-fov") == "60" && !checked("camera-near-given") && !checked("camera-far-given"));
    // Beside a checkbox, a field shows no label of its own but still has a name.
    check(ui::take(host.runtime->semantic("camera-near")).name == "Near");

    // The wheel zooms beside the panel, not over it, and the fields follow.
    const auto near_text = text("camera-near");
    wheel({500, 200});
    check(executed() == Ids{"camera.zoom"} && text("camera-near") != near_text);
    wheel(host.center("camera-panel-title"));
    check(executed().empty());

    // It opens at the left of the view. A person drags it by its title, within the window, and it stays there.
    const auto scene = ui::content_box(*host.runtime, "viewport").value();
    const auto first = host.box("camera-panel");
    check(first.origin.x == scene.origin.x + 8 && first.origin.y >= scene.origin.y);
    const auto drag = [&](Point by) {
        const auto from = host.center("camera-panel-title");
        host.send(PointerDown{{1}, from, PointerButton::primary, {}});
        host.send(PointerMove{{1}, {from.x + by.x, from.y + by.y}, {}});
        host.send(PointerUp{{1}, {from.x + by.x, from.y + by.y}, PointerButton::primary, {}});
    };
    const Point beside{first.origin.x + 4, first.origin.y + first.size.height / 2};
    wheel(beside);
    check(executed().empty());
    drag({100, 0});
    check(host.box("camera-panel").origin == Point{first.origin.x + 100, first.origin.y});
    wheel(beside); // Now over the scene.
    check(executed() == Ids{"camera.zoom"});
    choose("adjust");
    choose("adjust");
    check(host.box("camera-panel").origin == Point{first.origin.x + 100, first.origin.y});
    drag({-1000, 0});
    check(host.box("camera-panel").origin == Point{0, first.origin.y});
    check(executed().empty());

    // The field of view applies with Enter, or when the focus goes on.
    type("camera-fov", "35.5");
    check(executed().empty());
    host.key(Key::enter);
    check(executed() == Ids{"camera.fov"} && host.workbench.display().fov == 35.5 && text("camera-fov") == "35.5");
    type("camera-fov", "50");
    host.click("camera-near-given");
    // A plane is given where it is, so nothing jumps.
    check(executed() == Ids{"camera.fov", "camera.clipping"} && host.workbench.display().fov == 50);
    check(checked("camera-near-given") && clipping().near_plane == double(planes().GetMin()) && !clipping().far_plane);
    type("camera-near", "0.25");
    host.key(Key::enter);
    check(executed() == Ids{"camera.clipping"} && clipping().near_plane == 0.25 && planes().GetMin() == 0.25f);
    // What is typed stays while the camera moves.
    type("camera-near", "0.2");
    wheel({500, 200});
    check(text("camera-near") == "0.2" && planes().GetMin() == 0.25f);
    // Escape closes the panel and drops it.
    host.key(Key::escape);
    check(!host.camera_panel->open().read() && clipping().near_plane == 0.25);
    choose("adjust");
    check(text("camera-near") == "0.25" && clipping().near_plane == 0.25);
    host.click("camera-far-given");
    type("camera-far", "90");
    host.key(Key::enter);
    check(clipping() == workbench::Clipping{true, 0.25, 90});
    // A near plane behind the far one is refused, and the field shows what holds.
    executed();
    host.fails = true;
    type("camera-near", "100");
    host.key(Key::enter);
    host.fails = false;
    check(executed() == Ids{"camera.clipping"} && clipping().near_plane == 0.25 && text("camera-near") == "0.25");
    host.click("camera-near-given");
    host.click("camera-far-given");
    check(clipping() == workbench::Clipping{} && !checked("camera-near-given"));
    executed();

    choose("auto_clipping");
    check(executed() == Ids{"camera.clipping"} && !clipping().automatic && text("camera-far") == "2000000");
    choose("auto_clipping");
    check(clipping() == workbench::Clipping{});

    // The aspect ratio is locked as it is, with a mask that takes no input.
    const auto& display = [&]() -> const workbench::DisplaySettings& { return host.workbench.display(); };
    const auto choose_in = [&](const std::string& submenu, const std::string& item) {
        host.click("view-menus-camera");
        host.click("view-menus-camera-menu-item-" + submenu);
        host.click("view-menus-camera-menu-item-" + submenu + "-menu-item-" + item);
    };
    const auto parts = [&] { // Of what is drawn around the camera's part of the view.
        const auto shown = host.runtime->presentation();
        return shown.tree.children(*shown.tree.find("camera-guides")).size();
    };
    executed();
    check(text("camera-aspect") == "1" && !checked("camera-aspect-locked") && parts() == 0);
    host.click("camera-aspect-locked");
    check(executed() == Ids{"camera.aspect"} && display().aspect == 1. && parts() == 2);
    check(display().guides.mask == workbench::CameraMask::full);
    wheel({580, 200});
    check(executed() == Ids{"camera.zoom"});
    choose_in("guides", "frame");
    check(executed() == Ids{"view.camera_guides"} && display().guides.frame && parts() == 3);
    const auto in_view = [&] {
        auto frame = host.box("camera-frame");
        const auto view = ui::content_box(*host.runtime, "viewport").value();
        frame.origin.x -= view.origin.x;
        frame.origin.y -= view.origin.y;
        return std::pair(frame, view.size);
    };
    auto [square, view] = in_view();
    check(square.size == Size{view.height, view.height} && square.origin == Point{(view.width - view.height) / 2, 0});
    type("camera-aspect", "4");
    host.key(Key::enter);
    check(executed() == Ids{"camera.aspect"} && display().aspect == 4. && text("camera-aspect") == "4");
    const auto wide = in_view().first;
    check(wide.size == Size{view.width, view.width / 4} && wide.origin == Point{0, (view.height - view.width / 4) / 2});
    choose_in("masking", "partial");
    check(display().guides.mask == workbench::CameraMask::partial && parts() == 3);
    choose_in("masking", "none");
    check(display().guides.mask == workbench::CameraMask::none && parts() == 1);
    choose_in("reticles", "inside");
    choose_in("reticles", "outside");
    check(display().guides == workbench::CameraGuides{workbench::CameraMask::none, true, true, true} && parts() == 21);
    // Without a ratio of its own, the free camera has nothing around it.
    host.click("camera-aspect-locked");
    check(!display().aspect && !checked("camera-aspect-locked") && parts() == 0);

    // An orthographic camera has no field of view.
    host.requested.push_back(workbench::UseCamera{SdfPath("/Camera")});
    host.settle();
    check(!host.runtime->semantic("camera-fov") && bool(host.runtime->semantic("camera-near")));
    host.click("camera-panel-close");
    check(!host.camera_panel->open().read() && !host.runtime->semantic("camera-near"));
    choose("adjust");
    choose("adjust");
    check(!host.camera_panel->open().read());
}

// Clicks in the scene select, and the pointer over it is told about, but only where no control is.
void picks_in_the_scene(const std::string& fixture) {
    // The panels on the left, and on the right a scene of 300 x 400 with a control over it.
    Host host([](Host& self) {
        const auto half = [](authoring::Element element) {
            return authoring::Column({std::move(element)}, {.style = {.height = Dimension::points(200)}});
        };
        auto scene = authoring::ExternalTextureView(
            "Viewport", "viewport",
            {authoring::Button(
                "Over", "test.over",
                {.node = {.id = "over", .style = {.stack_horizontal = Align::end, .stack_vertical = Align::end}}})},
            {.node = {.id = "viewport", .style = {.width = Dimension::points(300)}, .pointer_through = true}});
        return authoring::Row({authoring::Column({half(self.panel->compose()), half(self.properties->compose())},
                                                 {.id = "left", .style = {.width = Dimension::points(500)}}),
                               std::move(scene)},
                              {.style = {.height = Dimension::points(400)}, .pointer_through = true});
    });
    const SdfPath object("/World/Object"), ground("/World/Ground");
    std::vector<std::pair<double, double>> picked;
    std::optional<workbench::Hit> shown = workbench::Hit{object, {}};
    bool can_pick = true;
    ui::PickInput input(
        *host.runtime, "viewport", [&] { return can_pick; },
        [&](double x, double y) {
            picked.emplace_back(x, y);
            return shown;
        },
        [&](workbench::Command command) { host.requested.push_back(std::move(command)); });
    host.open(fixture);
    const auto send = [&](auto event) {
        const InputEvent sent{std::chrono::microseconds(++host.time), std::move(event)};
        input.handle(sent, ui::dispatch(*host.runtime, sent), host.workbench);
        host.settle();
    };
    const auto click = [&](Point at, Modifiers modifiers = {}, PointerButton button = PointerButton::primary) {
        send(PointerDown{{1}, at, button, modifiers});
        send(PointerUp{{1}, at, button, modifiers});
    };
    const auto& selection = host.workbench.selection();
    click({575, 100});
    check(picked == std::vector{std::pair{0.25, 0.25}} && selection == SdfPathVector{object});
    check(host.summary() == "/World/Object");
    // Without an answer, a click is not one on the background, which would clear the selection.
    can_pick = false;
    click({575, 100});
    check(std::exchange(can_pick, true) == false && picked.size() == 1 && selection == SdfPathVector{object});
    shown->prim = ground;
    click({575, 100}, {.shift = true});
    check(selection == SdfPathVector{object, ground});
    click({575, 100}, {.control = true});
    check(selection == SdfPathVector{object} && picked.size() == 3);
    // These are not for picking: the camera's, other buttons, a control over the scene, and the panel beside it.
    click({575, 100}, {.alt = true});
    click({575, 100}, {}, PointerButton::secondary);
    click(host.center("over"));
    click({150, 390});
    check(picked.size() == 3 && selection == SdfPathVector{object});
    shown.reset();
    click({575, 100});
    check(selection.empty() && picked.size() == 4);

    // The panel names the instances.
    host.requested.push_back(workbench::SelectPrims{{ground}, {{ground, {4}}}});
    host.settle();
    check(host.summary() == "/World/Ground, instance 4");
    host.requested.push_back(workbench::SelectPrims{{ground}, {{ground, {0, 1, 2, 3, 4, 5, 6}}}});
    host.settle();
    check(host.summary() == "/World/Ground, instances 0, 1, 2, 3, 4, 5, ... (7)");

    shown = workbench::Hit{object, {}};
    picked.clear();
    const auto told = [&] { return input.under_pointer(host.workbench); };
    send(PointerMove{{1}, {650, 200}, {}});
    check(told().empty() && picked.empty());
    host.requested.push_back(workbench::ShowPrimInfo{true});
    host.settle();
    check(!told().empty() && told().front() == "/World/Object (Mesh)" && picked == std::vector{std::pair{0.5, 0.5}});
    // It picks once for several moves, and again after a change of the stage.
    send(PointerMove{{1}, {651, 200}, {}});
    send(PointerMove{{1}, {652, 200}, {}});
    check(!told().empty() && picked.size() == 2);
    const auto stage = host.workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());
    stage->DefinePrim(SdfPath("/World/Added"));
    host.settle();
    check(!told().empty() && picked.size() == 3);
    // Not during a press, over a control, beside the scene, or once the pointer is gone.
    send(PointerDown{{1}, {650, 200}, PointerButton::middle, {.alt = true}});
    send(PointerMove{{1}, {660, 200}, {}});
    check(told().empty());
    send(PointerUp{{1}, {660, 200}, PointerButton::middle, {}});
    send(PointerMove{{1}, {650, 200}, {}});
    check(!told().empty());
    send(PointerMove{{1}, host.center("over"), {}});
    check(told().empty());
    send(PointerMove{{1}, {650, 200}, {}});
    check(!told().empty());
    send(PointerCancel{{1}});
    check(told().empty());
    send(PointerMove{{1}, {150, 390}, {}});
    check(told().empty());
}

// The slider, the fields and the arrow keys choose the time and the playback range.
void operates_the_timeline(const std::string& fixture) {
    Host host([](Host& self) {
        return authoring::Column(
            {authoring::Column({self.panel->compose()}, {.style = {.height = Dimension::points(200)}}),
             authoring::Column({self.properties->compose()}, {.style = {.height = Dimension::points(140)}}),
             self.timeline->compose()},
            {.style = {.width = Dimension::points(800), .height = Dimension::points(400)}});
    });
    ui::take(host.runtime->resize({800, 400}));
    host.open(fixture);
    const auto executed = [&] { return std::exchange(host.executed, {}); };
    using Ids = std::vector<std::string>;
    const auto text = [&](const char* id) { return host.runtime->semantic(id).value->value.value_or(""); };
    const auto time = [&] { return host.workbench.time(); };
    const auto arrow = [&](Key key) {
        const bool taken = host.timeline->handle({std::chrono::microseconds(++host.time), KeyDown{key}});
        host.settle();
        return taken;
    };
    // Replaces a field's text, without accepting it.
    const auto type = [&](const char* id, const std::string& number) {
        host.click(id);
        host.key(Key::a, {.control = true});
        host.type(number);
    };
    check(text("frame") == "0" && text("range-start") == "0" && text("range-end") == "48");
    check(host.box("frames-track").size.width > 150); // It takes the room that the fields leave.
    check(host.runtime->semantic("frames").value->name == "Frames" && text("frames") == "0");

    // Without a focus, the arrows step. The slider and the fields show the new time.
    check(arrow(Key::right) && time() == 1 && text("frame") == "1");
    check(arrow(Key::left) && arrow(Key::left) && time() == 48 && text("frame") == "48");
    check(!arrow(Key::up) && executed() == Ids{"time.step", "time.step", "time.step"});

    // A drag scrubs, and a key on the slider steps to the next frame.
    const auto track = host.box("frames-track");
    const auto y = track.origin.y + track.size.height / 2;
    host.send(PointerDown{{1}, {track.origin.x + track.size.width / 2, y}});
    check(time() == 24 && text("frame") == "24");
    host.send(PointerMove{{1}, {track.origin.x + 1, y}});
    check(time() == 0);
    host.send(PointerMove{{1}, {track.origin.x + track.size.width / 2, y}});
    host.send(PointerUp{{1}, {track.origin.x + track.size.width / 2, y}});
    check(!arrow(Key::right)); // The slider has the focus and takes the arrows for itself.
    host.key(Key::right);
    check(time() == 25 && executed() == Ids(4, "time.set"));

    // A field changes the time once its text is accepted, and Escape gives the text up.
    type("frame", "12.1");
    check(time() == 25 && text("frame") == "12.1" && executed().empty());
    host.key(Key::enter);
    check(time() == 12.1 && executed() == Ids{"time.set"});
    host.key(Key::up);
    check(std::abs(time() - 13.1) < 1e-9);
    type("frame", "7");
    host.key(Key::escape);
    check(std::abs(time() - 13.1) < 1e-9 && text("frame") == "13.1");
    // Playback does not replace a text that is being typed, and leaving the field accepts it.
    type("frame", "7");
    host.requested.push_back(workbench::SetTime{30});
    host.settle();
    check(text("frame") == "7");
    host.click("prims-item-/World");
    check(time() == 7 && text("frame") == "7");
    // Leaving it gives up a text that is not a time in the range, and changes nothing if nothing was typed.
    for (const auto* typed : {"x", "49"}) {
        type("frame", typed);
        host.click("prims-item-/World");
        check(time() == 7 && text("frame") == "7");
    }
    executed();
    host.click("frame");
    host.requested.push_back(workbench::SetTime{10.0 / 3});
    host.settle();
    host.click("prims-item-/World");
    check(time() == 10.0 / 3 && executed() == Ids{"time.set", "selection.set"});
    // More decimals than are shown are kept.
    host.requested.push_back(workbench::SetTime{10.0 / 3});
    host.settle();
    check(text("frame") == "3.33" && time() == 10.0 / 3);
    executed();

    // The ends of the range, which move the time along. One that lies after the other is refused.
    type("range-start", "12");
    host.key(Key::enter);
    check(host.workbench.playback_range() == workbench::TimeRange{12, 48} && time() == 12 && text("frame") == "12");
    type("range-end", "20.5");
    host.key(Key::enter);
    check(host.workbench.playback_range() == workbench::TimeRange{12, 20.5});
    check(executed() == Ids{"playback.range", "playback.range"});
    type("range-end", "3");
    ui::dispatch(*host.runtime, {std::chrono::microseconds(++host.time), KeyDown{Key::enter}});
    for (auto& command : std::exchange(host.requested, {}))
        check(host.workbench.execute({std::move(command)}).outcome == workbench::Outcome::refused);
    host.settle();
    check(text("range-end") == "20.5" && host.workbench.playback_range().end == 20.5);
    // A time outside the range is shown in the field, and at the end of the slider.
    host.requested.push_back(workbench::SetTime{100});
    host.settle();
    check(text("frame") == "100" && time() == 100);
    executed();

    host.click("play");
    check(host.workbench.playing() && host.runtime->semantic("play").value->name == "Stop");
    check(arrow(Key::left) && time() == 20 && executed() == Ids{"playback.set", "time.step"});

    // Nothing to choose from: the slider and the frame are disabled, and the ends still give the stage a range.
    host.open(SdfLayer::CreateAnonymous("still.usda")->GetIdentifier());
    check(text("frame") == "0" && text("range-end") == "0" && !arrow(Key::right));
    host.click("frames-track");
    check(executed().empty());
    type("range-end", "5");
    host.key(Key::enter);
    host.click("play");
    host.key(Key::space);
    check(host.workbench.playback_range() == workbench::TimeRange{0, 5} && arrow(Key::right) && time() == 1);
    // A range with more frames than a slider has stops.
    const auto large = SdfLayer::CreateAnonymous("large.usda");
    large->SetStartTimeCode(0.1);
    large->SetEndTimeCode(9e6);
    host.open(large->GetIdentifier());
    check(text("frame") == "0.1" && time() == 0.1);
    // A typed time keeps its digits, more than single precision has.
    type("frame", "8388608.123");
    host.key(Key::enter);
    check(time() == 8388608.123);
}

void operates_the_view_menu() {
    const auto layer = SdfLayer::CreateAnonymous("view.usda");
    for (const char* path : {"/Solo", "/A/Same", "/B/Same"}) {
        const auto prim = SdfCreatePrimInLayer(layer, SdfPath(path));
        prim->SetSpecifier(SdfSpecifierDef);
        prim->SetTypeName("Camera");
        if (prim->GetNameParent()) prim->GetNameParent()->SetSpecifier(SdfSpecifierDef);
    }
    Host host([](Host& self) {
        const auto half = [](authoring::Element element) {
            return authoring::Column({std::move(element)}, {.style = {.width = Dimension::points(450)}});
        };
        return authoring::Column({self.view_menu->compose(),
                                  authoring::Row({half(self.panel->compose()), half(self.properties->compose())})},
                                 {.style = {.height = Dimension::points(400)}});
    });
    host.open(layer->GetIdentifier());
    using Ids = std::vector<std::string>;
    const auto executed = [&] { return std::exchange(host.executed, {}); };
    const auto& display = [&]() -> const workbench::DisplaySettings& { return host.workbench.display(); };
    const auto item = [](const std::string& menu, const std::string& key) {
        return "view-menus-" + menu + "-menu-item-" + key;
    };
    const auto choose = [&](const std::string& menu, const std::string& first, const std::string& second = "") {
        host.click("view-menus-" + menu);
        check(host.view_menu->open_menu() == menu);
        host.click(item(menu, first));
        if (!second.empty()) host.click(item(menu, first) + "-menu-item-" + second);
        check(host.view_menu->open_menu().empty());
    };
    // Whether an item in a submenu is checked.
    const auto checked = [&](const std::string& menu, const std::string& first, const std::string& second) {
        host.click("view-menus-" + menu);
        host.click(item(menu, first));
        const auto node = host.runtime->semantic(item(menu, first) + "-menu-item-" + second);
        check(bool(node));
        const auto result = node.value->selected.value_or(false);
        host.click("view-menus-" + menu); // Closes it.
        check(host.view_menu->open_menu().empty());
        return result;
    };

    using workbench::Shading;
    check(checked("display", "shading", "smooth") && !checked("display", "shading", "points"));
    choose("display", "shading", "points");
    check(display().shading == Shading::points && executed() == Ids{"view.shading"});
    check(checked("display", "shading", "points") && !checked("display", "shading", "smooth"));
    choose("display", "complexity", "very_high");
    check(display().complexity == workbench::Complexity::very_high && checked("display", "complexity", "very_high"));
    choose("display", "background", "white");
    check(display().background == workbench::Background::white && checked("display", "background", "white"));
    executed();
    // Every item that is on or off changes its own setting only, and back.
    using Item = std::array<const char*, 3>;
    const std::vector<std::pair<Item, bool workbench::Purposes::*>> purposes{
        {{"display", "purposes", "guide"}, &workbench::Purposes::guide},
        {{"display", "purposes", "proxy"}, &workbench::Purposes::proxy},
        {{"display", "purposes", "render"}, &workbench::Purposes::render}};
    const std::vector<std::pair<Item, bool workbench::BoundingBoxes::*>> boxes{
        {{"display", "boxes", "shown"}, &workbench::BoundingBoxes::shown},
        {{"display", "boxes", "aligned"}, &workbench::BoundingBoxes::aligned},
        {{"display", "boxes", "oriented"}, &workbench::BoundingBoxes::oriented},
        {{"display", "boxes", "playback"}, &workbench::BoundingBoxes::during_playback}};
    const std::vector<std::pair<Item, bool workbench::Lights::*>> lights{
        {{"display", "dome_visible", ""}, &workbench::Lights::dome_visible},
        {{"lights", "scene", ""}, &workbench::Lights::scene},
        {{"lights", "camera", ""}, &workbench::Lights::camera},
        {{"lights", "dome", ""}, &workbench::Lights::dome}};
    const std::vector<std::pair<Item, bool workbench::HeadsUp::*>> heads_up{
        {{"display", "hud", "shown"}, &workbench::HeadsUp::shown},
        {{"display", "hud", "subtree"}, &workbench::HeadsUp::subtree},
        {{"display", "hud", "camera"}, &workbench::HeadsUp::camera},
        {{"display", "hud", "performance"}, &workbench::HeadsUp::performance},
        {{"display", "hud", "gpu"}, &workbench::HeadsUp::gpu}};
    const auto toggles = [&](const auto& items, auto group, const char* command) {
        for (const auto& [keys, member] : items) {
            const auto before = display();
            auto expected = before;
            expected.*group.*member = !(before.*group.*member);
            choose(keys[0], keys[1], keys[2]);
            check(display() == expected && executed() == Ids{command});
            choose(keys[0], keys[1], keys[2]);
            check(display() == before && executed() == Ids{command});
        }
    };
    toggles(purposes, &workbench::DisplaySettings::purposes, "view.purposes");
    toggles(boxes, &workbench::DisplaySettings::boxes, "view.boxes");
    toggles(lights, &workbench::DisplaySettings::lights, "view.lights");
    toggles(heads_up, &workbench::DisplaySettings::heads_up, "view.hud");
    choose("display", "info");
    check(host.workbench.prim_info() && executed() == Ids{"pick.info"});
    choose("select", "models");
    check(host.workbench.pick_mode() == workbench::PickMode::models && executed() == Ids{"pick.mode"});

    // The cameras by name, or by path where two have the same.
    const SdfPath solo("/Solo"), same("/B/Same");
    const auto label = [&](const std::string& key) {
        host.click("view-menus-camera");
        host.click(item("camera", "cameras"));
        const auto node = host.runtime->semantic(item("camera", "cameras") + "-menu-item-" + key);
        const auto result = node ? node.value->name : std::string();
        host.click("view-menus-camera");
        return result;
    };
    check(label("/Solo") == "Solo" && label("/B/Same") == "/B/Same" && label("more").empty());
    check(checked("camera", "cameras", "free"));
    choose("camera", "cameras", "/B/Same");
    check(host.workbench.scene_camera() == same && checked("camera", "cameras", "/B/Same"));
    choose("camera", "cameras", "free");
    check(host.workbench.scene_camera().IsEmpty() && executed() == Ids{"camera.use", "camera.use"});
    // Only a selected camera can be set active.
    host.click("view-menus-camera");
    host.click(item("camera", "use_selected"));
    check(executed().empty() && host.workbench.scene_camera().IsEmpty());
    host.click("view-menus-camera");
    host.requested.push_back(workbench::SelectPrims{{solo}});
    host.settle();
    choose("camera", "use_selected");
    check(host.workbench.scene_camera() == solo);
    host.click("view-menus-camera");
    host.click(item("camera", "toggle_framed")); // Nothing was framed yet.
    check(host.workbench.scene_camera() == solo);
    host.click("view-menus-camera");
    choose("camera", "reset");
    check(host.workbench.scene_camera().IsEmpty() && host.images.empty());
    choose("camera", "toggle_framed");
    check(host.workbench.scene_camera() == solo);
    choose("camera", "toggle_framed");
    check(host.workbench.scene_camera().IsEmpty());
    choose("camera", "copy");
    choose("camera", "save");
    using ImageRequest = ui::ViewMenu::ImageRequest;
    check(host.images == std::vector{ImageRequest::copy, ImageRequest::save});

    // More cameras than the menu lists. The rest are in the prim tree.
    const auto stage = host.workbench.stage();
    for (int i = 0; i < 20; ++i) stage->DefinePrim(SdfPath("/More" + std::to_string(i)), TfToken("Camera"));
    host.settle();
    check(label("more").starts_with("3 more") && !label("/More16").empty() && label("/More17").empty());
    executed();

    // The keys that the menu shows.
    const auto press = [&](KeyDown key) {
        const InputEvent event{std::chrono::microseconds(++host.time), key};
        host.view_menu->handle(event, ui::dispatch(*host.runtime, event), host.workbench);
        host.settle();
    };
    const Modifiers control{.control = true};
    const std::vector<std::pair<Key, Shading>> modes{
        {Key::digit0, Shading::wireframe},       {Key::digit1, Shading::wireframe_on_surface},
        {Key::digit2, Shading::smooth},          {Key::digit3, Shading::flat},
        {Key::digit4, Shading::points},          {Key::digit6, Shading::geometry},
        {Key::digit7, Shading::geometry_smooth}, {Key::digit8, Shading::geometry_flat}};
    for (const auto& [key, mode] : modes) {
        press({key, control});
        check(display().shading == mode);
    }
    press({Key::b, control});
    check(!display().boxes.shown);
    press({Key::d, control});
    check(!display().heads_up.shown);
    // Each way to type = or + raises the complexity. It stays at the ends.
    using workbench::Complexity;
    const Modifiers both{.shift = true, .control = true};
    host.requested.push_back(workbench::SetComplexity{Complexity::low});
    host.settle();
    press({Key::minus, control});
    check(display().complexity == Complexity::low);
    press({Key::equal, control});
    check(display().complexity == Complexity::medium);
    press({Key::equal, both});
    check(display().complexity == Complexity::high);
    press({Key::plus, control});
    check(display().complexity == Complexity::very_high);
    press({Key::equal, control});
    check(display().complexity == Complexity::very_high);
    press({Key::minus, control});
    check(display().complexity == Complexity::high);
    executed();
    press({Key::b, {}});
    press({Key::d, {}});
    press({Key::equal, {}});
    press({Key::minus, both});
    press({Key::digit0, {}});
    press({Key::digit5, control});
    press({.key = Key::b, .modifiers = control, .repeat = true});
    check(executed().empty());
}

void controls_the_renderer(const std::string& fixture) {
    Host host([](Host& self) {
        return authoring::Column({self.view_menu->compose(), self.renderer_dialog->compose()},
                                 {.style = {.height = Dimension::points(400)}});
    });
    host.open(fixture);
    using Ids = std::vector<std::string>;
    const auto executed = [&] { return std::exchange(host.executed, {}); };
    const std::string menu = "view-menus-renderer", item = menu + "-menu-item-";
    const auto open = [&](const std::string& submenu = "") {
        host.click(menu);
        if (!submenu.empty()) host.click(item + submenu);
    };
    const auto selected = [&](const std::string& id) {
        return ui::take(host.runtime->semantic(id)).selected.value_or(false);
    };
    const auto value = [&](std::size_t i) { return host.renderer.all[i].value; };
    using workbench::SettingValue;

    // What the renderer offers is in the menu.
    open("outputs");
    check(selected(item + "outputs-menu-item-color") && !selected(item + "outputs-menu-item-depth"));
    host.click(item + "outputs-menu-item-depth");
    check(host.workbench.display().output == "depth" && executed() == Ids{"view.aov"});
    open("outputs");
    check(selected(item + "outputs-menu-item-depth"));
    host.click(menu);
    for (const bool on : {true, false}) {
        open("settings");
        check(selected(item + "settings-menu-item-flag") != on);
        host.click(item + "settings-menu-item-flag");
        check(value(0) == SettingValue(on) && executed() == Ids{"renderer.settings"});
        open();
        check(selected(item + "pause") != on);
        host.click(item + "pause");
        check(host.renderer.is_paused == on && executed() == Ids{"renderer.pause"});
        open();
        host.click(item + "stop");
        check(host.renderer.is_stopped == on && executed() == Ids{"renderer.stop"});
    }
    const auto press = [&](Key key) {
        const InputEvent event{std::chrono::microseconds(++host.time), KeyDown{key, {.control = true}}};
        host.view_menu->handle(event, ui::dispatch(*host.runtime, event), host.workbench);
        host.settle();
    };
    press(Key::p);
    press(Key::backslash);
    check(host.renderer.is_paused && host.renderer.is_stopped && executed() == Ids{"renderer.pause", "renderer.stop"});
    press(Key::p);
    press(Key::backslash);
    check(!host.renderer.is_paused && !host.renderer.is_stopped);
    executed();
    // One that cannot do it.
    host.renderer.background = false;
    open();
    host.click(item + "pause");
    host.click(item + "stop");
    host.click(menu);
    press(Key::p);
    press(Key::backslash);
    check(executed().empty());

    // All settings in the dialog.
    const auto show = [&] {
        open("settings");
        host.click(item + "settings-menu-item-more");
        check(host.renderer_dialog->is_open() && host.view_menu->open_menu().empty());
    };
    const auto field = [](int i) { return "renderer-setting-" + std::to_string(i); };
    const auto text = [&](int i) { return ui::take(host.runtime->semantic(field(i))).value.value_or(""); };
    const auto type = [&](int i, const std::string& typed) {
        host.click(field(i));
        host.key(Key::a, {.control = true});
        host.type(typed);
    };
    show();
    check(!selected(field(0)) && text(1) == "16" && text(2) == "0.1" && text(3) == "none");
    host.click(field(0));
    type(1, "8");
    type(2, "0.25");
    type(3, "some text");
    check(executed().empty() && value(1) == SettingValue(16)); // Until it is applied.
    host.click("renderer-apply");
    check(value(0) == SettingValue(true) && value(1) == SettingValue(8) && value(2) == SettingValue(0.25f) &&
          value(3) == SettingValue(std::string("some text")));
    check(host.renderer_dialog->is_open() && executed() == Ids{"renderer.settings"});
    host.click("renderer-apply"); // Nothing more to change.
    check(executed().empty());
    // A whole number is rounded to one.
    type(1, "2.6");
    host.click("renderer-apply");
    check(value(1) == SettingValue(3) && text(1) == "3");
    // What the renderer does not accept stays for the person to correct.
    host.fails = true;
    type(3, "bad");
    host.click("renderer-apply");
    host.fails = false;
    check(text(3) == "bad" && value(3) == SettingValue(std::string("some text")));
    executed();
    // The defaults are only filled in. A change from elsewhere shows at once, beside what was typed.
    host.click("renderer-defaults");
    check(text(1) == "16" && text(3) == "none" && value(1) == SettingValue(3));
    host.requested.push_back(workbench::SetRendererSettings{{{TfToken("whole"), 5}}});
    host.settle();
    check(text(1) == "5" && text(2) == "0.1");
    host.click("renderer-cancel");
    check(!host.renderer_dialog->is_open() && value(2) == SettingValue(0.25f));
    show();
    check(selected(field(0)) && text(1) == "5" && text(3) == "some text"); // Not what was typed before.
    host.click("renderer-defaults");
    host.click("renderer-accept");
    check(!host.renderer_dialog->is_open() && value(0) == SettingValue(false) && value(1) == SettingValue(16) &&
          value(2) == SettingValue(0.1f) && value(3) == SettingValue(std::string("none")));
    show();
    host.key(Key::escape);
    check(!host.renderer_dialog->is_open());
    executed();

    // Another renderer brings its own settings and outputs, and the first one still has its fields later.
    open();
    check(selected(item + "first") && !selected(item + "second"));
    host.click(item + "second");
    check(host.renderer.current == "second" && host.view_menu->open_menu().empty() &&
          executed() == Ids{"renderer.use"});
    open("outputs");
    check(selected(item + "second") && !selected(item + "first"));
    check(!host.runtime->semantic(item + "outputs-menu-item-depth"));
    host.click(menu);
    show();
    check(text(0) == "4" && !host.runtime->semantic(field(1)));
    type(0, "7");
    host.click("renderer-apply");
    check(value(0) == SettingValue(7) && host.renderer_dialog->is_open());
    type(0, "8");
    executed();
    // One that does not start leaves everything as it was, also what was typed.
    host.fails = true;
    host.requested.push_back(workbench::UseRenderer{TfToken("broken")});
    host.settle();
    host.fails = false;
    check(host.renderer.current == "second" && host.renderer_dialog->is_open() && text(0) == "8");
    // An agent can switch while a person has the dialog open, whose fields are then of no use.
    host.requested.push_back(workbench::UseRenderer{TfToken("first")});
    host.settle();
    check(!host.renderer_dialog->is_open() && host.renderer.of_other[0].value == SettingValue(7));
    show();
    check(!selected(field(0)) && text(1) == "16" && text(3) == "none");
    type(1, "3");
    host.click("renderer-accept");
    check(value(1) == SettingValue(3));
    host.requested.push_back(workbench::UseRenderer{TfToken("second")});
    host.settle();
    show();
    check(text(0) == "7");
}

void describes_the_view(const std::string& fixture) {
    workbench::Workbench workbench;
    const auto execute = [&](workbench::Command command) {
        check(workbench.execute({std::move(command)}).outcome == workbench::Outcome::succeeded);
    };
    execute(workbench::OpenStage{fixture});
    ui::RenderFigures figures{.renderer = "Storm", .hgi = "Vulkan", .width = 640, .height = 480};

    // What was not measured or reported is said to be so.
    auto text = ui::heads_up(workbench, figures);
    check(text.renderer == "Hydra: Storm\nHgi: Vulkan\nSize: 640 x 480");
    check(text.view == "Camera: Free\nComplexity: Low");
    check(text.figures == "Render (CPU): not measured\nPlayback: stopped" && text.subtree.empty());
    FakeRenderer renderer;
    workbench.use(&renderer);
    execute(workbench::ShowOutput{TfToken("depth")});
    check(ui::heads_up(workbench, figures).renderer == "Hydra: Storm\nHgi: Vulkan\nSize: 640 x 480\nAOV: depth");
    execute(workbench::ShowOutput{});
    execute(workbench::StopRenderer{});
    check(ui::heads_up(workbench, figures).renderer.starts_with("Hydra: Storm (stopped)\n"));
    execute(workbench::PauseRenderer{});
    check(ui::heads_up(workbench, figures).renderer.starts_with("Hydra: Storm (paused)\n"));
    execute(workbench::ShowHeadsUp{{.performance = false, .gpu = true}});
    check(
        ui::heads_up(workbench, figures).figures ==
        "GPU scene span: not measured\nGPU renderer: not measured\nGPU memory: not reported\nSamples done: not reported");

    figures.render = 1.234;
    figures.interval = 20;
    figures.gpu_span = 2;
    figures.gpu_renderer = 1.5;
    figures.memory = {.total = 1234567, .topology = 999, .textures = 0};
    figures.samples = "16";
    check(ui::heads_up(workbench, figures).figures ==
          "GPU scene span: 2.00 ms\nGPU renderer: 1.50 ms\nGPU memory: 1.23 MB\n  topology: 999 B\n  textures: 0 B\n"
          "Samples done: 16");
    execute(workbench::ShowHeadsUp{});
    check(ui::heads_up(workbench, figures).figures == "Render (CPU): 1.23 ms\nPlayback: stopped");
    execute(workbench::SetPlaying{true});
    check(ui::heads_up(workbench, figures).figures == "Render (CPU): 1.23 ms\nPlayback: 20.00 ms (50.00 FPS)");
    figures.interval.reset();
    check(ui::heads_up(workbench, figures).figures == "Render (CPU): 1.23 ms\nPlayback: not measured");
    execute(workbench::SetPlaying{false});

    execute(workbench::UseCamera{SdfPath("/Camera")});
    execute(workbench::SetComplexity{workbench::Complexity::very_high});
    execute(workbench::SelectPrims{{SdfPath("/World/Object")}});
    execute(workbench::ShowHeadsUp{{.subtree = true}});
    text = ui::heads_up(workbench, figures);
    check(text.view == "Camera: Camera\nComplexity: Very High");
    check(text.subtree == "Prims: 1\nMesh: 1\nCVs: 0\nVerts: 4\nFaces: 1");
    execute(workbench::ShowHeadsUp{{.shown = false, .gpu = true, .subtree = true}});
    check(ui::heads_up(workbench, figures) == ui::HeadsUpText{});

    // An asset can have any number of types.
    const auto layer = SdfLayer::CreateAnonymous("types.usda");
    for (int i = 10; i < 40; ++i) {
        const auto prim = SdfCreatePrimInLayer(layer, SdfPath("/Prim" + std::to_string(i)));
        prim->SetSpecifier(SdfSpecifierDef);
        prim->SetTypeName("Type" + std::to_string(i));
    }
    execute(workbench::OpenStage{layer->GetIdentifier()});
    execute(workbench::ShowHeadsUp{{.subtree = true}});
    text = ui::heads_up(workbench, figures);
    check(text.subtree.find("Type29: 1\nOther types: 10\nCVs") != std::string::npos);
}

// A person grants, approves and refuses. Nothing is approved that has only just appeared.
void decides_about_agents() {
    BuiltinFontShaper fonts;
    ui::take(default_fonts::register_default_fonts(fonts));
    authoring::Runtime runtime(
        authoring::RuntimeOptions{.viewport = {1200, 400}, .text = &fonts, .composes_from_state = true});
    std::vector<std::pair<std::uint64_t, bool>> decisions;
    ui::AgentPanel panel(runtime, load_view("agent.kumihimo"),
                         [&](std::uint64_t id, bool approved) { decisions.emplace_back(id, approved); });
    ui::take(runtime.mount([&] { return panel.compose(); }));
    int time = 0;
    const auto click = [&](const std::string& id) {
        const auto shown = runtime.presentation();
        const auto node = shown.tree.find(id);
        check(bool(node));
        Rect box;
        for (const auto& each : shown.layout.boxes)
            if (each.node == *node) box = each.visible_bounds();
        check(box.size.width > 0 && box.size.height > 0);
        const Point at{box.origin.x + box.size.width / 2, box.origin.y + box.size.height / 2};
        for (const bool down : {true, false}) {
            const auto when = std::chrono::microseconds(++time);
            ui::dispatch(runtime, down ? InputEvent{when, PointerDown{{1}, at, PointerButton::primary}}
                                       : InputEvent{when, PointerUp{{1}, at, PointerButton::primary}});
        }
    };
    const auto has = [&](const char* id) { return bool(runtime.presentation().tree.find(id)); };
    using workbench::Permission;
    workbench::Permissions permissions;
    check(!has("agent-permissions") && !has("agent-request"));
    check(panel.show("default", permissions, {}) && !panel.show("default", permissions, {}));
    check(has("agent-permissions") && !has("agent-request") && !panel.chosen());

    click("agent-reads");
    check(panel.chosen() == workbench::Permissions{.read = true});
    click("agent-view-state-option-allow");
    click("agent-edit-option-ask");
    click("agent-external-access-option-ask");
    permissions = {
        .read = true, .view_state = Permission::allow, .edit = Permission::ask, .external_access = Permission::ask};
    check(panel.chosen() == permissions);
    panel.show("default", permissions, {});
    check(!panel.chosen());
    // What was granted elsewhere is shown.
    permissions.edit = Permission::refuse;
    check(panel.show("default", permissions, {}) && !panel.chosen());
    check(runtime.semantic("agent-edit-option-refuse").value->selected.value_or(false));

    ui::AgentPanel::Request request{4, "time.set", workbench::Kind::view_state, "{\"time\":5}", 2};
    const auto wait = [] { std::this_thread::sleep_for(ui::AgentPanel::reading_time); };
    check(panel.show("default", permissions, request) && !panel.show("default", permissions, request));
    const auto name = [&](const char* id) { return runtime.semantic(id).value->name; };
    check(name("agent-asked").find("time.set") != std::string::npos && name("agent-arguments") == request.arguments);
    check(name("agent-others").starts_with("2"));
    click("agent-approve"); // Too soon.
    check(decisions.empty());
    wait();
    click("agent-approve");
    check(decisions == std::vector<std::pair<std::uint64_t, bool>>{{4, true}});
    // Another request takes its place under the pointer.
    request = {5, "stage.open", workbench::Kind::external_access, "{}", 0};
    panel.show("default", permissions, request);
    check(!has("agent-others"));
    click("agent-approve");
    check(decisions.size() == 1);
    click("agent-refuse"); // This does no harm.
    check(decisions.back() == std::pair<std::uint64_t, bool>(5, false));
    panel.show("", permissions, {});
    check(!has("agent-permissions") && !has("agent-request"));
}

// The dialog groups the flags, shows who else sets them, and turns them on and off.
void sets_debug_flags() {
    Host host([](Host& self) { return self.debug_flags->compose(); });
    ui::take(host.runtime->resize({1100, 600})); // Room for the whole dialog.
    auto& dialog = host.debug_flags;
    const std::string flag = "USD_CHANGES", item = "debug-flags-item-";
    const auto has = [&](const std::string& id) { return bool(host.runtime->semantic(id)); };
    const auto state = [&](const std::string& row) {
        return ui::take(host.runtime->semantic(authoring::table_cell_id("debug-flags", row, "state")))
            .value.value_or("");
    };
    check(!dialog->show() && !has("debug-flags"));
    ui::take(host.runtime->update([&](authoring::Change& change) { dialog->open(change); }));
    check(dialog->is_open() && !dialog->show());
    // The borders of the headers can be dragged, but the keyboard starts at the rows, and one Tab stop holds them all.
    const auto focused = [&] { return host.runtime->focused().value_or(""); };
    check(focused().starts_with(item));
    const auto start = focused();
    host.key(Key::tab, {.shift = true});
    check(focused() == "debug-flags-resize-name");
    host.key(Key::right, {.control = true});
    check(focused() == "debug-flags-resize-state");
    host.key(Key::tab);
    check(focused() == start);
    const auto names = [&] { return host.box("debug-flags-column-name").size.width; };
    const auto from = host.center("debug-flags-resize-name");
    const auto before = names();
    host.send(PointerDown{{1}, from, PointerButton::primary, {}});
    host.send(PointerMove{{1}, {from.x - 40, from.y}, {}});
    host.send(PointerUp{{1}, {from.x - 40, from.y}, PointerButton::primary, {}});
    check(names() == before - 40);
    ui::take(host.runtime->update([&](authoring::Change& change) { change.reveal_item("debug-flags", "group-USD"); }));
    check(!has(item + "flag-" + flag));
    host.click(item + "group-USD");
    check(dialog->show() && host.executed.empty());
    ui::take(host.runtime->update(
        [&](authoring::Change& change) { change.reveal_item("debug-flags", "flag-USD_CHANGES"); }));
    check(state("flag-" + flag) == "Off");
    host.click(item + "flag-" + flag);
    check(host.executed == std::vector<std::string>{"debug.flag"} && TfDebug::IsDebugSymbolNameEnabled(flag));
    check(dialog->show() && state("flag-" + flag) == "On" && state("group-USD") == "1 on");
    TfDebug::SetDebugSymbolsByName(flag, false);
    check(dialog->show() && state("flag-" + flag) == "Off");
    host.click("debug-flags-close");
    check(!dialog->is_open() && !dialog->show() && !has("debug-flags"));
}

// Passes on what its input has.
class PassingSceneIndex : public HdSingleInputFilteringSceneIndexBase {
public:
    explicit PassingSceneIndex(const HdSceneIndexBaseRefPtr& input) : HdSingleInputFilteringSceneIndexBase(input) {}
    HdSceneIndexPrim GetPrim(const SdfPath& path) const override { return _GetInputSceneIndex()->GetPrim(path); }
    SdfPathVector GetChildPrimPaths(const SdfPath& path) const override {
        return _GetInputSceneIndex()->GetChildPrimPaths(path);
    }

protected:
    void _PrimsAdded(const HdSceneIndexBase&, const HdSceneIndexObserver::AddedPrimEntries& entries) override {
        _SendPrimsAdded(entries);
    }
    void _PrimsRemoved(const HdSceneIndexBase&, const HdSceneIndexObserver::RemovedPrimEntries& entries) override {
        _SendPrimsRemoved(entries);
    }
    void _PrimsDirtied(const HdSceneIndexBase&, const HdSceneIndexObserver::DirtiedPrimEntries& entries) override {
        _SendPrimsDirtied(entries);
    }
};

void looks_into_hydra() {
    // A name that a key has to spell out.
    const TfToken numbers("num/bers"), nested("nested"), list("list"), block("block");
    const auto prim = [&](VtIntArray values) {
        const HdDataSourceBaseHandle elements[] = {HdRetainedTypedSampledDataSource<float>::New(1.5f)};
        return HdRetainedContainerDataSource::New(
            nested,
            HdRetainedContainerDataSource::New(numbers, HdRetainedTypedSampledDataSource<VtIntArray>::New(values)),
            list, HdRetainedSmallVectorDataSource::New(1, elements), block, HdBlockDataSource::New());
    };
    const auto scene = HdRetainedSceneIndex::New();
    const SdfPath world("/World"), mesh("/World/Mesh");
    scene->AddPrims(
        {{world, TfToken("scope"), HdRetainedContainerDataSource::New()}, {mesh, TfToken("mesh"), prim({3, 4})}});
    scene->SetDisplayName("The input");
    auto terminal = TfCreateRefPtr(new PassingSceneIndex(scene));
    HdSceneIndexNameRegistry::GetInstance().RegisterNamedSceneIndex("Test", terminal);

    Host host([](Host& self) {
        return authoring::Column({self.scene->compose()}, {.style = {.height = Dimension::points(400)}});
    });
    auto& panel = host.scene;
    const auto has = [&](const std::string& id) { return bool(host.runtime->semantic(id)); };
    const auto cell = [&](const char* table, const std::string& row, const char* column) {
        return ui::take(host.runtime->semantic(authoring::table_cell_id(table, row, column))).value.value_or("");
    };
    const auto summary = [&] { return ui::take(host.runtime->semantic("scene-summary")).name; };
    // What a person did is shown at once, and only once.
    const auto click = [&](const std::string& id) {
        host.click(id);
        check(panel->show(false) && !panel->show(false) && !panel->show(true));
    };
    check(!panel->show(true)); // Closed.
    ui::take(host.runtime->update([&](authoring::Change& change) { panel->toggle(change); }));
    check(panel->open().read() && panel->show(false) && !panel->show(true));
    check(has("scene-prims-item-/World") && !has("scene-prims-item-/World/Mesh"));
    click("scene-prims-toggle-/World");
    check(cell("scene-prims", "/World/Mesh", "type") == "mesh");
    check(!has("scene-sources-item-nested"));
    click("scene-prims-item-/World/Mesh");
    check(cell("scene-sources", "nested", "kind") == "Container" && cell("scene-sources", "list", "kind") == "Vector" &&
          cell("scene-sources", "block", "kind") == "Block");
    click("scene-sources-toggle-list");
    click("scene-sources-item-list/i0");
    check(summary() == "i0: float" && cell("scene-value", "0", "value") == "1.5");
    click("scene-sources-toggle-nested");
    click("scene-sources-item-nested/num~2fbers");
    check(summary().ends_with(", 2 elements") && cell("scene-value", "1", "value") == "4");
    click("scene-sources-item-block");
    check(summary() == "block: no value of its own" && !has(authoring::table_cell_id("scene-value", "0", "value")));
    click("scene-sources-item-nested/num~2fbers");

    // A prim without children stops being a branch once it was expanded.
    click("scene-prims-toggle-/World/Mesh");
    check(!has("scene-prims-toggle-/World/Mesh"));

    // Changes come with the frames.
    scene->AddPrims({{mesh, TfToken("mesh"), prim({3, 4, 5})}});
    check(!panel->show(false) && panel->show(true) && cell("scene-value", "2", "value") == "5");
    scene->DirtyPrims({{SdfPath("/World"), HdDataSourceLocator(nested)}});
    check(!panel->show(true)); // Nothing that is shown differs.

    // The input is in the list, and the prim stays selected in it.
    host.click("scene-index");
    host.key(Key::down);
    host.key(Key::enter);
    check(panel->show(false) &&
          ui::take(host.runtime->semantic("scene-index")).value.value_or("").ends_with("The input"));
    check(cell("scene-value", "2", "value") == "5");
    scene->RemovePrims({{mesh}});
    check(panel->show(true) && !has("scene-sources-item-nested") && summary() == "No data source selected");

    // The panel does not keep the scene alive.
    terminal = {};
    check(HdSceneIndexNameRegistry::GetInstance().GetRegisteredNames().empty());
    check(panel->show(true) && !has("scene-prims-item-/World"));
    click("scene-close");
    check(!panel->open().read());
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("Usage: ui_test <tests/fixtures/flat_shapes.usda> <apps/kumi-usd/views>");
        view_directory = argv[2];
        browses(argv[1]);
        searches(argv[1]);
        follows_the_stage(argv[1]);
        shows_unloaded_prims();
        switches_variants();
        follows_random_edits();
        shows_many_prims();
        survives_deep_stages();
        inspects(argv[1]);
        explains_the_selection(argv[1]);
        shows_values();
        shows_kinds_of_prims();
        toggles_visibility();
        chooses_draw_modes();
        scrolls_sideways();
        resizes_columns();
        shows_many_properties();
        waits_out_of_the_window();
        moves_the_camera(argv[1]);
        adjusts_the_free_camera(argv[1]);
        picks_in_the_scene(argv[1]);
        operates_the_timeline(argv[1]);
        operates_the_view_menu();
        controls_the_renderer(argv[1]);
        describes_the_view(argv[1]);
        decides_about_agents();
        sets_debug_flags();
        looks_into_hydra();
        std::cout << "UI test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
