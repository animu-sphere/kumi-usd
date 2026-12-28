// Observes a stage session without a window, GPU or UI.
#include "../workbench/fake_renderer.hpp"
#include <inspection/observer.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/debug.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/imaging/hd/retainedDataSource.h>
#include <pxr/imaging/hd/retainedSceneIndex.h>
#include <pxr/imaging/hd/sceneIndex.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/primRange.h>
#pragma warning(pop)
#include <iostream>
#include <source_location>
#include <stdexcept>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd::inspection;
using namespace kumiusd::workbench;
using Why = Unavailable::Why;

namespace {

void check(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) throw std::runtime_error("Check failed at line " + std::to_string(where.line()));
}

template<class T>
void check_not(const Observed<T>& observed, Why why, std::source_location where = std::source_location::current()) {
    check(!observed && observed.unavailable().why == why && !observed.unavailable().reason.empty(), where);
}

void run(Workbench& workbench, Command command, std::source_location where = std::source_location::current()) {
    check(workbench.execute({std::move(command)}).outcome == Outcome::succeeded, where);
}

// Keeps the layer, which the stage opens by its identifier.
struct Scene {
    explicit Scene(const std::string& text) : layer(SdfLayer::CreateAnonymous("scene.usda")) {
        check(layer->ImportFromString("#usda 1.0\n" + text));
        run(workbench, OpenStage{layer->GetIdentifier()});
    }
    SdfLayerRefPtr layer;
    Workbench workbench;
    DiagnosticLog log;
    Observer observer{workbench, log};
};

struct FakeHost : Host {
    std::optional<Frame> last;
    Observed<Frame> last_frame() const override {
        if (last) return *last;
        return Unavailable{Why::unmeasured, "No frame yet"};
    }
    Observed<Presentation> presentation() const override { return Unavailable{Why::unmeasured, "No frame yet"}; }
};

void observes_the_session(const std::string& fixture) {
    Workbench workbench;
    DiagnosticLog log;
    FakeHost host;
    const Observer observer(workbench, log, &host), headless(workbench, log);
    check_not(observer.session(), Why::missing);
    check_not(observer.stage(), Why::missing);
    check_not(observer.prims(), Why::missing);
    check_not(observer.properties(SdfPath("/World")), Why::missing);
    check_not(headless.presentation(), Why::unsupported);
    check(observer.diagnostics()->state.revision == 0);

    run(workbench, OpenStage{fixture});
    const SdfPath object("/World/Object");
    run(workbench, SelectPrims{{object, SdfPath("/World")}, {{object, {4, 7}}}});
    run(workbench, SearchPrims{"obj"});
    run(workbench, SetTime{12});
    auto session = observer.session();
    check(session && session->state.revision == workbench.revision() && session->stage == fixture);
    check_not(session->state.frame, Why::unmeasured);
    check_not(headless.session()->state.frame, Why::unsupported);
    check_not(session->renderer, Why::unsupported);
    check(session->selected == 2 && session->selection.size() == 2 && session->selection[0].path == object &&
          session->selection[0].instances == 2 && session->selection[0].first_instances == std::vector{4, 7} &&
          session->selection[1].instances == 0);
    check(session->search == "obj" && session->time == 12 && !session->playing &&
          session->playback_range == TimeRange{0, 48} && session->frame_length == 1);

    // Observing does not decide what the view is. Asking for it does.
    check_not(session->view, Why::unmeasured);
    check(!workbench.known_camera());
    const auto camera = workbench.camera();
    check(*observer.session()->view == camera);
    run(workbench, UseCamera{SdfPath("/Camera")});
    session = observer.session();
    check(session->camera == SdfPath("/Camera") && *session->view == workbench.camera());

    FakeRenderer renderer;
    workbench.use(&renderer);
    host.last = Frame{.id = 5, .revision = workbench.revision(), .time = 12, .first = 3};
    session = observer.session();
    check(session->renderer && session->renderer->outputs.size() == 2 && session->renderer->settings == renderer.all &&
          session->renderer->can_pause && !session->renderer->paused && session->renderer->id == "first" &&
          session->renderer->choices == renderer.choices());
    check(session->state.frame->id == 5 && session->state.frame->first == 3);

    const auto stage = observer.stage();
    check(stage && stage->root_layer == fixture && stage->default_prim == "World" && stage->up_axis == "Y" &&
          stage->range == TimeRange{0, 48} && stage->time_codes_per_second == 24 && stage->used_layers == 2 &&
          !stage->masked);

    // A large selection is cut, but its size is told.
    std::set<int> many;
    for (int i = 0; i < 250; ++i) many.insert(i);
    run(workbench, SelectPrims{{object}, {{object, many}}});
    session = observer.session();
    check(session->selection[0].instances == 250 && session->selection[0].first_instances.size() == 100);
}

// Every way through pages gives what UsdPrimRange does.
void lists_prims() {
    Scene scene(R"(def Xform "Model" (kind = "component")
{
    def Xform "Shapes"
    {
        def Cube "Cube" { }
        def Sphere "Sphere" { }
    }
    def Xform "Off" (active = false) { }
    over "Undefined" { }
}
def Xform "One" (instanceable = true; references = </Model>) { }
def Xform "Two" (instanceable = true; references = </Model>) { }
class "Class"
{
    def Cube "Cube" { }
}
)");
    const auto& observer = scene.observer;
    const auto stage = scene.workbench.stage();
    const auto all = [&](PrimQuery query) {
        SdfPathVector paths;
        for (std::optional<PrimQuery> next = query; next;) {
            const auto page = observer.prims(*next);
            check(page && page->rows.size() <= query.count && page->state.revision == scene.workbench.revision());
            for (const auto& row : page->rows) paths.push_back(row.path);
            next = page->next;
        }
        return paths;
    };
    for (int bits = 0; bits < 16; ++bits) {
        const PrimKinds kinds{bool(bits & 1), bool(bits & 2), bool(bits & 4), bool(bits & 8)};
        SdfPathVector expected;
        for (const auto& prim : UsdPrimRange::Stage(stage, predicate(kinds))) expected.push_back(prim.GetPath());
        expected.insert(expected.begin(), SdfPath::AbsoluteRootPath());
        if (kinds.prototypes)
            for (const auto& prototype : stage->GetPrototypes())
                for (const auto& prim : UsdPrimRange(prototype, predicate(kinds))) expected.push_back(prim.GetPath());
        for (const std::size_t count : {1, 2, 3, 100}) check(all({.kinds = kinds, .count = count}) == expected);
    }
    check(all({.root = SdfPath("/Model"), .levels = 0}) == SdfPathVector{SdfPath("/Model")});
    check(all({.root = SdfPath("/Model"), .levels = 1, .count = 1}) ==
          SdfPathVector{SdfPath("/Model"), SdfPath("/Model/Shapes"), SdfPath("/Model/Off")});
    check(all({.root = SdfPath("/One"), .name = "CUBE"}) == SdfPathVector{SdfPath("/One/Shapes/Cube")});
    check(all({.root = SdfPath("/Model/Shapes"), .count = 1}).size() == 3); // Does not go on to its siblings.

    const auto model = observer.prims({.root = SdfPath("/Model"), .levels = 1})->rows;
    check(model[0].type == "Xform" && model[0].kind == "component" && model[0].children && !model[0].instance);
    check(!model[2].active && !model[2].children);
    const auto one = observer.prims({.root = SdfPath("/One"), .levels = 1})->rows;
    check(one[0].instance && !one[0].in_instance && one[1].in_instance);
    const auto prototype = stage->GetPrototypes().front().GetPath();
    check(all({.root = prototype, .count = 1}).size() == 5);

    check_not(observer.prims({.root = SdfPath("/Nowhere")}), Why::missing);
    check_not(observer.prims({.root = SdfPath("Model")}), Why::missing);
    check_not(observer.prims({.root = SdfPath("/Model.kind")}), Why::missing);
    check_not(observer.prims({.count = 0}), Why::invalid);
    check_not(observer.prims({.count = PrimQuery::count_limit + 1}), Why::invalid);
    check_not(observer.prims({.after = SdfPath("/Model")}), Why::invalid);
    const auto revision = scene.workbench.revision();
    for (const char* after : {"/One", "/Model/Undefined", "/Model/Shapes/Cube", "/Nowhere"})
        check_not(
            observer.prims({.root = SdfPath("/Model"), .levels = 1, .after = SdfPath(after), .revision = revision}),
            Why::invalid);
}

// A change between two pages is told, instead of a mixture.
void tells_of_changes(const std::string& fixture) {
    Workbench workbench;
    DiagnosticLog log;
    const Observer observer(workbench, log);
    run(workbench, OpenStage{fixture});
    const SdfPath object("/World/Object");
    const auto prims = observer.prims({.count = 2});
    const auto properties = observer.properties(object, {.count = 2});
    check(prims->next && properties->next && observer.prims(*prims->next) &&
          observer.properties(object, *properties->next));

    const auto revision = workbench.revision();
    const auto selection = workbench.selection();
    workbench.stage()->GetPrimAtPath(SdfPath("/World/Hidden")).SetActive(false);
    check_not(observer.session(), Why::outdated);
    check_not(observer.stage(), Why::outdated);
    check_not(observer.prims(), Why::outdated);
    check_not(observer.properties(object), Why::outdated);
    check(!workbench.settled() && workbench.revision() == revision); // Observing did not settle it.
    workbench.settle();
    check(workbench.settled() && observer.stage()->state.revision == revision + 1);
    check_not(observer.prims(*prims->next), Why::outdated);
    check_not(observer.properties(object, *properties->next), Why::outdated);
}

void pages_through_objects(const std::string& fixture) {
    Workbench workbench;
    DiagnosticLog log;
    const Observer observer(workbench, log);
    run(workbench, OpenStage{fixture});
    const auto stage = workbench.stage();
    const SdfPath object("/World/Object"), moving("/World/Object.xformOp:translate");
    const auto whole = read_property_rows(stage, object, 0, 1);
    check(whole.total == whole.rows.size());
    std::vector<PropertyRow> rows;
    for (std::optional<Page> next = Page{.count = 3}; next;) {
        const auto page = observer.properties(object, *next);
        check(page && page->total == whole.total && page->content.time == 0);
        rows.insert(rows.end(), page->content.rows.begin(), page->content.rows.end());
        next = page->next;
        run(workbench, SetTime{workbench.time() + 1}); // The pages keep to the time of the first.
    }
    check(rows == whole.rows);
    check(observer.value(moving, {.time = 48})->content.rows[0].value == "(0.5, 0, 0)");
    run(workbench, SetTime{0});
    check(observer.value(moving)->content.rows[0].value == "(-0.5, 0, 0)");
    check(workbench.selection().empty()); // Nothing had to be selected.

    const auto metadata = observer.metadata(object);
    check(metadata && metadata->content.object == object &&
          metadata->content.rows == read_metadata_rows(stage, object, 1).rows);
    const auto second = observer.metadata(object, {1, 1, workbench.revision(), 0.0});
    check(second->content.rows == std::vector{metadata->content.rows[1]} && second->first == 1 &&
          second->total == metadata->total);
    check(observer.layers(object)->content.rows == read_layer_rows(stage, object, 0, 1).rows);
    check(observer.composition(object)->content.rows == read_composition_rows(stage, object, 1).rows);
    check(observer.layers(SdfPath("/")) && observer.metadata(SdfPath("/")) && observer.properties(SdfPath("/")));

    for (const char* path : {"/Nowhere", "World", "/World.nothing"}) {
        check_not(observer.properties(SdfPath(path)), Why::missing);
        check_not(observer.value(SdfPath(path)), Why::missing);
        check_not(observer.metadata(SdfPath(path)), Why::missing);
        check_not(observer.layers(SdfPath(path)), Why::missing);
        check_not(observer.composition(SdfPath(path)), Why::missing);
    }
    check_not(observer.value(object), Why::missing);
    check_not(observer.metadata(object, {.count = 0}), Why::invalid);
    check_not(observer.metadata(object, {.count = Page::count_limit + 1}), Why::invalid);
    check_not(observer.metadata(object, {.first = 1}), Why::invalid);
    check_not(observer.metadata(object, {.time = std::numeric_limits<double>::infinity()}), Why::invalid);
    const auto at = [&](std::size_t first) { return Page{first, 10, workbench.revision(), 0.0}; };
    check_not(observer.metadata(object, at(100'000)), Why::invalid);
    check_not(observer.value(moving, at(std::size_t(-1))), Why::invalid);
}

void pages_through_values() {
    Scene scene(R"(def "Prim"
{
    int[] none = []
    rel targets = [</A>, </B>, </C>]
    double curve.spline = {
        0: 1; post held,
        10: 5; post held,
        20: 9; post held,
    }
}
)");
    VtIntArray numbers(12'345);
    for (std::size_t i = 0; i < numbers.size(); ++i) numbers[i] = int(i) * 2;
    scene.workbench.stage()
        ->GetPrimAtPath(SdfPath("/Prim"))
        .CreateAttribute(TfToken("numbers"), SdfValueTypeNames->IntArray)
        .Set(numbers);
    scene.workbench.settle();
    // Past the number of rows that the inspector can hold.
    std::size_t count = 0;
    for (std::optional<Page> next = Page{.count = 1000}; next;) {
        const auto page = scene.observer.value(SdfPath("/Prim.numbers"), *next);
        check(page && page->total == numbers.size());
        for (const auto& row : page->content.rows) {
            check(row.index == std::to_string(count) && row.value == std::to_string(count * 2));
            ++count;
        }
        next = page->next;
    }
    check(count == numbers.size());
    const auto none = scene.observer.value(SdfPath("/Prim.none"));
    check(none && none->total == 0 && none->content.rows.empty() && !none->next);
    const auto revision = scene.workbench.revision();
    const auto target = scene.observer.value(SdfPath("/Prim.targets"), {1, 1, revision, 0.0});
    check(target->content.rows.size() == 1 && target->content.rows[0].value == "/B" && target->total == 3 &&
          target->next->first == 2);
    const auto knots = scene.observer.value(SdfPath("/Prim.curve"), {.count = 2});
    check(knots->content.kind == ValueRows::Kind::spline && knots->content.knots.size() == 2 && knots->total == 3 &&
          scene.observer.value(SdfPath("/Prim.curve"), *knots->next)->content.knots[0].time == "20");
}

// A search without results ends its pages in between.
void bounds_each_page() {
    Scene scene("");
    {
        const SdfChangeBlock block;
        for (std::size_t i = 0; i < PrimQuery::visit_limit + 10; ++i)
            SdfPrimSpec::New(scene.layer, "Prim" + std::to_string(i), SdfSpecifierDef);
        SdfPrimSpec::New(scene.layer, "Wanted", SdfSpecifierDef);
    }
    scene.workbench.settle();
    const auto first = scene.observer.prims({.name = "wanted"});
    check(first && first->rows.empty() && first->next);
    const auto second = scene.observer.prims(*first->next);
    check(second && second->rows.size() == 1 && second->rows[0].path == SdfPath("/Wanted") && !second->next);
}

void keeps_messages() {
    Workbench workbench;
    DiagnosticLog log;
    const Observer observer(workbench, log);
    check(observer.diagnostics()->rows.empty() && !observer.diagnostics()->next);
    check_not(observer.diagnostics(1), Why::invalid);
    check_not(observer.diagnostics(0, 0), Why::invalid);
    for (int i = 1; i <= 3; ++i) log.add({.message = "Message\n" + std::to_string(i)});
    const auto page = observer.diagnostics(0, 2);
    check(page->rows.size() == 2 && page->rows[0].number == 1 && page->rows[0].message == "Message 1" &&
          page->next == 2 && page->dropped == 0);
    const auto rest = observer.diagnostics(*page->next, 2);
    check(rest->rows.size() == 1 && rest->rows[0].number == 3 && !rest->next);
    log.add({.message = std::string(100'000, 'x')});
    check(log.kept().back().message.size() == DiagnosticLog::message_limit + 3);
    for (std::size_t i = 0; i < DiagnosticLog::capacity; ++i) log.add({.message = "More"});
    check(log.kept().size() == DiagnosticLog::capacity && log.last() == DiagnosticLog::capacity + 4);
    check(observer.diagnostics()->dropped == 4 && observer.diagnostics()->rows[0].number == 5);
    check(observer.diagnostics(3)->dropped == 1 && observer.diagnostics(4)->dropped == 0);
    check(observer.diagnostics(log.last())->rows.empty() && !observer.diagnostics(log.last())->next);
}

void looks_into_hydra() {
    Scene stage("def \"Prim\"\n{\n}\n");
    auto& workbench = stage.workbench;
    FakeHost host;
    const Observer observer(workbench, stage.log, &host);
    check_not(stage.observer.hydra_scenes(), Why::unsupported);
    check_not(observer.hydra_scenes(), Why::unmeasured);
    host.last = Frame{.id = 1, .revision = workbench.revision()};
    check(observer.hydra_scenes()->rows.empty());
    check_not(observer.hydra_prims(), Why::missing);

    const auto make = [&](const char* name) {
        const auto scene = HdRetainedSceneIndex::New();
        HdSceneIndexNameRegistry::GetInstance().RegisterNamedSceneIndex(name, scene);
        return scene;
    };
    const TfToken group("group"), numbers("numbers"), list("list"), empty("empty");
    const auto prim = [&](VtIntArray values) {
        const HdDataSourceBaseHandle elements[] = {HdRetainedTypedSampledDataSource<float>::New(1.5f), nullptr};
        return HdRetainedContainerDataSource::New(
            group,
            HdRetainedContainerDataSource::New(numbers, HdRetainedTypedSampledDataSource<VtIntArray>::New(values)),
            list, HdRetainedSmallVectorDataSource::New(2, elements), empty, HdBlockDataSource::New());
    };
    auto first = make("A"), second = make("B");
    const SdfPath world("/World"), mesh("/World/Mesh");
    for (const char* path : {"/World", "/World/Mesh", "/World/Other", "/World/Third"})
        first->AddPrims({{SdfPath(path), TfToken("mesh"), prim({3, 4, 5})}});
    const auto scenes = observer.hydra_scenes();
    check(scenes->total == 2 && scenes->rows[0].key == "A" && scenes->rows[1].key == "B" &&
          scenes->state.frame->id == 1);

    // Pages have every child once, in the first scene index unless another one is named.
    std::vector<SdfPath> paths;
    for (std::optional<HydraQuery> query = HydraQuery{.prim = world, .count = 2}; query;) {
        const auto page = observer.hydra_prims(*query);
        check(page && page->total == 3 && page->query.index == "A" && page->query.scene);
        for (const auto& row : page->rows) paths.push_back(row.path);
        query = page->next;
    }
    std::ranges::sort(paths);
    check(paths == std::vector{mesh, SdfPath("/World/Other"), SdfPath("/World/Third")});
    check(observer.hydra_prims({.prim = mesh})->rows.empty());
    check_not(observer.hydra_prims({.prim = SdfPath("/Nowhere")}), Why::missing);
    check_not(observer.hydra_prims({.index = "B", .prim = mesh}), Why::missing);
    check_not(observer.hydra_prims({.index = "C"}), Why::missing);
    check_not(observer.hydra_prims({.prim = SdfPath("World")}), Why::invalid);
    check_not(observer.hydra_prims({.prim = mesh.AppendProperty(list)}), Why::invalid);
    check_not(observer.hydra_prims({.prim = {}}), Why::invalid);
    check_not(observer.hydra_prims({.source = {"group"}}), Why::invalid);
    check_not(observer.hydra_prims({.prim = world, .first = 1}), Why::invalid);
    for (const std::size_t count : {0, 1001}) check_not(observer.hydra_prims({.count = count}), Why::invalid);

    using Kind = kumiusd::hydra::DataSource::Kind;
    const auto kind = [&](std::vector<std::string> source, const char* name) {
        const auto page = observer.hydra_sources({.prim = mesh, .source = std::move(source)});
        for (const auto& row : page->rows)
            if (row.name == name) return row.kind;
        throw std::runtime_error(std::string("There is no data source ") + name);
    };
    check(kind({}, "group") == Kind::container && kind({}, "list") == Kind::vector && kind({}, "empty") == Kind::block);
    check(kind({"group"}, "numbers") == Kind::value && kind({"list"}, "i0") == Kind::value);
    check_not(observer.hydra_sources({.prim = mesh, .source = {"group", "none"}}), Why::missing);
    check_not(observer.hydra_sources({.prim = SdfPath("/Nowhere")}), Why::missing);

    const auto single = observer.hydra_value({.prim = mesh, .source = {"list", "i0"}});
    check(single->type == "float" && !single->array && single->complete && single->rows.size() == 1 &&
          single->rows[0].value == "1.5" && !single->next);
    HydraQuery asked{.prim = mesh, .source = {"group", "numbers"}, .count = 2};
    auto page = observer.hydra_value(asked);
    check(page->array && page->total == 3 && page->rows.size() == 2 && page->next);
    // Looking into the other one between two pages does no harm.
    check(observer.hydra_prims({.index = "B"})->rows.empty());
    const auto rest = observer.hydra_value(*page->next);
    check(rest->rows.size() == 1 && rest->rows[0].index == "2" && rest->rows[0].value == "5" && !rest->next);
    for (const char* name : {"group", "list", "empty"})
        check_not(observer.hydra_value({.prim = mesh, .source = {name}}), Why::missing);
    check_not(observer.hydra_value({.prim = mesh}), Why::missing);
    check_not(observer.hydra_value({.prim = mesh, .source = {"list", "i2"}}), Why::missing);
    asked.first = 3;
    asked.scene = page->query.scene;
    check_not(observer.hydra_value(asked), Why::invalid);

    // Pages never mix two scenes, neither after a change nor when another scene index gets the name.
    first->DirtyPrims({{mesh, HdDataSourceLocator(group)}});
    check_not(observer.hydra_value(*page->next), Why::outdated);
    page = observer.hydra_value({.prim = mesh, .source = {"group", "numbers"}, .count = 2});
    first = {};
    check_not(observer.hydra_value(*page->next), Why::missing);
    first = make("A");
    first->AddPrims({{mesh, TfToken("mesh"), prim({6, 7, 8})}});
    check_not(observer.hydra_value(*page->next), Why::outdated);

    // Hydra is behind the stage until the next frame.
    workbench.stage()->GetPrimAtPath(SdfPath("/Prim")).SetActive(false);
    check_not(observer.hydra_scenes(), Why::outdated);
    workbench.settle();
    check_not(observer.hydra_scenes(), Why::outdated);
    check_not(observer.hydra_prims(), Why::outdated);
    host.last->revision = workbench.revision();
    check(observer.hydra_scenes()->total == 2);
}

void lists_debug_flags() {
    Workbench workbench; // Without a stage.
    DiagnosticLog log;
    const Observer observer(workbench, log);
    std::vector<DebugFlag> flags;
    std::optional<FlagQuery> query = FlagQuery{.count = 7};
    while (query) {
        const auto page = observer.debug_flags(*query);
        check(!page->rows.empty() && page->rows.size() <= 7);
        flags.insert(flags.end(), page->rows.begin(), page->rows.end());
        query = page->next;
    }
    check(flags.size() > 7 && flags == debug_flags());
    run(workbench, SetDebugFlag{"USD_CHANGES"});
    const auto found = observer.debug_flags({.name = "usd_changes"});
    check(found->rows.size() == 1 && found->rows[0].name == "USD_CHANGES" && found->rows[0].on && !found->next);
    run(workbench, SetDebugFlag{"USD_CHANGES", false});
    check(!observer.debug_flags({.name = "usd_changes"})->rows[0].on);
    check(observer.debug_flags({.name = "no such flag"})->rows.empty());
    check_not(observer.debug_flags({.count = 0}), Why::invalid);
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("Usage: inspection_test <tests/fixtures/flat_shapes.usda>");
        observes_the_session(argv[1]);
        lists_prims();
        tells_of_changes(argv[1]);
        pages_through_objects(argv[1]);
        pages_through_values();
        bounds_each_page();
        keeps_messages();
        looks_into_hydra();
        lists_debug_flags();
        std::cout << "Inspection test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
