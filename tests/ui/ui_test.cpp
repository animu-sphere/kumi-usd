// Operates the panels as a person does, with pointer, wheel, key and text events, without a window or GPU.
#include <ui/dispatch.hpp>
#include <ui/prim_panel.hpp>
#include <kumihimo/default_fonts/font_roles.hpp>
#include <kumihimo/fonts_builtin/builtin_font_shaper.hpp>
#pragma warning(push, 0)
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <fstream>
#include <iostream>
#include <iterator>
#include <source_location>
#include <stdexcept>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd;
using namespace kumihimo;

namespace {

void check(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) throw std::runtime_error("Check failed at line " + std::to_string(where.line()));
}

std::string view_path;

authoring::LoadedView load_view() {
    std::ifstream file(view_path, std::ios::binary);
    const std::string source{std::istreambuf_iterator<char>(file), {}};
    return ui::take(authoring::Runtime::load_view(source, "prims.kumihimo"));
}

struct Host {
    Host() {
        ui::take(default_fonts::register_default_fonts(fonts));
        runtime.emplace(authoring::RuntimeOptions{.viewport = {300, 400}, .text = &fonts, .composes_from_state = true});
        panel.emplace(*runtime, load_view(),
                      [this](workbench::Command command) { requested.push_back(std::move(command)); });
        ui::take(runtime->mount([this] { return panel->compose(); }));
    }

    // Executes what the panel asked for, as the application does after every event.
    void settle() {
        for (auto& command : std::exchange(requested, {})) {
            executed.emplace_back(workbench::id(command));
            check(workbench.execute({std::move(command)}).outcome == workbench::Outcome::succeeded);
        }
        workbench.settle();
        panel->show(workbench);
        check(!panel->show(workbench));
    }
    void open(const std::string& path) {
        requested.push_back(workbench::OpenStage{path});
        settle();
        executed.clear();
    }
    template<class Event> void send(Event event) {
        const InputEvent input{std::chrono::microseconds(++time), std::move(event)};
        panel->observe(input);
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
    // The visible rows from top to bottom, with > before a selected one.
    std::string rows() const {
        std::string result;
        const auto area = box("prims");
        for (const auto& node : runtime->inspection().semantics.nodes) {
            if (node.role != SemanticRole::tree_item) continue;
            const auto bounds = node.visible_bounds(runtime->presentation().layout);
            if (bounds.size.height <= 0 || bounds.origin.y >= area.origin.y + area.size.height) continue;
            result += (node.selected.value_or(false) ? ">" : "") + node.name + "\n";
        }
        return result;
    }

    BuiltinFontShaper fonts;
    workbench::Workbench workbench;
    std::optional<authoring::Runtime> runtime;
    std::optional<ui::PrimPanel> panel;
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
    host.key(Key::left);
    host.key(Key::left);
    check(host.runtime->focused() == "prims-item-/World" && host.rows() == "Camera\nWorld\n");
    host.key(Key::home);
    check(host.runtime->focused() == "prims-item-/Camera");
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
    check(host.workbench.prim_rows()->rows.size() == count + 1);
    check(host.runtime->semantic("prims").value->item_count == std::uint64_t(count + 1));
    check(host.runtime->inspection().semantics.nodes.size() < 100);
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
    for (int i = 0; i < 80; ++i) {
        path = path.AppendChild(TfToken("P" + std::to_string(i)));
        SdfCreatePrimInLayer(layer, path)->SetSpecifier(SdfSpecifierDef);
    }
    Host host;
    host.open(layer->GetIdentifier());
    host.requested.push_back(workbench::SelectPrims{{path}});
    host.settle();
    check(host.workbench.prim_rows()->rows.size() == 80);
    check(host.runtime->semantic("prims").value->item_count == std::uint64_t(max_document_depth));
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Usage: ui_test <tests/fixtures/flat_shapes.usda> <prims.kumihimo>");
        view_path = argv[2];
        browses(argv[1]);
        searches(argv[1]);
        follows_the_stage(argv[1]);
        shows_many_prims();
        survives_deep_stages();
        std::cout << "UI test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
