// Exercises the stage session through its commands, without a window, GPU or UI.
#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/errorMark.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/prim.h>
#pragma warning(pop)
#include <cmath>
#include <iostream>
#include <limits>
#include <source_location>
#include <stdexcept>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd::workbench;
using kumiusd::usd::Diagnostic;

namespace {

void check(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) throw std::runtime_error("Check failed at line " + std::to_string(where.line()));
}

void check_refused(Workbench& workbench, const Request& request,
                   std::source_location where = std::source_location::current()) {
    const auto stage = workbench.stage();
    const auto selection = workbench.selection();
    const auto time = workbench.time();
    const auto playing = workbench.playing();
    const auto revision = workbench.revision();
    const auto result = workbench.execute(request);
    check(result.outcome == Outcome::refused && !result.diagnostics.empty(), where);
    check(result.revision == revision && workbench.revision() == revision && workbench.stage() == stage &&
              workbench.selection() == selection && workbench.time() == time && workbench.playing() == playing,
          where);
}

void check_succeeds(Workbench& workbench, const Request& request,
                    std::source_location where = std::source_location::current()) {
    const auto result = workbench.execute(request);
    check(result.outcome == Outcome::succeeded && result.revision == workbench.revision(), where);
}

const SdfPath object("/World/Object"), ground("/World/Ground");

void declares_commands() {
    check(id(OpenStage{}) == "stage.open" && kind(OpenStage{}) == Kind::external_access);
    check(id(SelectPrims{}) == "selection.set" && kind(SelectPrims{}) == Kind::view_state);
    check(id(SetTime{}) == "time.set" && kind(SetTime{}) == Kind::view_state);
    check(id(SetPlaying{}) == "playback.set" && kind(SetPlaying{}) == Kind::view_state);
}

void opens(const std::string& fixture) {
    Workbench workbench;
    check(!workbench.stage() && workbench.revision() == 0 && !workbench.animating());
    workbench.settle();
    workbench.advance(1);
    check_refused(workbench, {SelectPrims{}});
    check_refused(workbench, {SetPlaying{true}});
    check_refused(workbench, {OpenStage{}});

    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.stage() && workbench.revision() == 1 && workbench.time() == 0);
    check_succeeds(workbench, {SelectPrims{{object}}});
    check_succeeds(workbench, {SetTime{12}});

    // A failed open keeps the session.
    const auto stage = workbench.stage();
    const auto failed = workbench.execute({OpenStage{fixture + ".missing.usda"}});
    check(failed.outcome == Outcome::failed && failed.diagnostics.size() >= 2 && failed.revision == 1);
    check(workbench.stage() == stage && workbench.selection() == SdfPathVector{object} && workbench.time() == 12);
    check(TfErrorMark().IsClean());

    // Another open replaces it, and requests based on the old stage are refused.
    check_succeeds(workbench, {OpenStage{fixture}});
    check(workbench.stage() != stage && workbench.revision() == 2);
    check(workbench.selection().empty() && workbench.time() == 0 && !workbench.playing());
    check_refused(workbench, {SelectPrims{{object}}, 1});
}

void reports_composition_errors() {
    const auto layer = SdfLayer::CreateAnonymous("broken.usda");
    check(layer->ImportFromString("#usda 1.0\ndef \"Broken\" (references = @./missing_reference.usda@) {}\n"));
    Workbench workbench;
    const auto result = workbench.execute({OpenStage{layer->GetIdentifier()}});
    check(result.outcome == Outcome::succeeded && result.diagnostics.size() == 1);
    check(result.diagnostics[0].severity == Diagnostic::Severity::warning &&
          result.diagnostics[0].message.find("missing_reference.usda") != std::string::npos);
}

void selects(const std::string& fixture) {
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    check_succeeds(workbench, {SelectPrims{{object, ground, object}}});
    check(workbench.selection() == SdfPathVector{object, ground} && workbench.revision() == 1);
    check_refused(workbench, {SelectPrims{{ground, SdfPath("/Nothing")}}});
    check_refused(workbench, {SelectPrims{{SdfPath("/World/Object.points")}}});
    check_refused(workbench, {SelectPrims{{SdfPath("World")}}});
    check_refused(workbench, {SelectPrims{{SdfPath()}}});
    check_succeeds(workbench, {SelectPrims{}});
    check(workbench.selection().empty());
}

void follows_changes(const std::string& fixture) {
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    check_succeeds(workbench, {SelectPrims{{object, ground}}});
    const auto stage = workbench.stage();
    stage->SetEditTarget(stage->GetSessionLayer());

    // One revision for a batch, and none without a change.
    check(stage->GetPrimAtPath(ground).SetMetadata(TfToken("comment"), std::string("one")));
    check(stage->GetPrimAtPath(ground).SetMetadata(TfToken("comment"), std::string("two")));
    check(workbench.revision() == 1);
    workbench.settle();
    workbench.settle();
    check(workbench.revision() == 2 && workbench.selection().size() == 2 && workbench.take_diagnostics().empty());

    // A change that is not settled yet already makes a request stale.
    stage->DefinePrim(SdfPath("/World/Added"));
    const auto stale = workbench.execute({SelectPrims{}, 2});
    check(stale.outcome == Outcome::refused && stale.revision == 3 && workbench.selection().size() == 2);
    check_succeeds(workbench, {SelectPrims{{ground, SdfPath("/World/Added")}}, 3});

    // A prim that disappears leaves the selection, which is reported once.
    check(stage->RemovePrim(SdfPath("/World/Added")));
    workbench.settle();
    check(workbench.revision() == 4 && workbench.selection() == SdfPathVector{ground});
    const auto diagnostics = workbench.take_diagnostics();
    check(diagnostics.size() == 1 && diagnostics[0].message.find("/World/Added") != std::string::npos);
    check(workbench.take_diagnostics().empty());

    // The replaced stage no longer counts.
    check_succeeds(workbench, {OpenStage{fixture}});
    stage->DefinePrim(SdfPath("/World/Late"));
    workbench.settle();
    check(workbench.revision() == 5);
}

void passes_time(const std::string& fixture) {
    // The fixture has 48 time codes at 24 per second, from 0.
    Workbench workbench;
    check_succeeds(workbench, {OpenStage{fixture}});
    workbench.advance(1);
    check(workbench.time() == 0 && !workbench.animating());
    check_succeeds(workbench, {SetPlaying{true}});
    check(workbench.animating());
    workbench.advance(0.5);
    check(std::abs(workbench.time() - 12) < 1e-9);
    workbench.advance(2);
    check(std::abs(workbench.time() - 12) < 1e-9);
    check_succeeds(workbench, {SetTime{-10}});
    check(workbench.time() == -10);
    workbench.advance(0);
    check(std::abs(workbench.time() - 38) < 1e-9);
    check_refused(workbench, {SetTime{std::numeric_limits<double>::quiet_NaN()}});
    check_refused(workbench, {SetTime{std::numeric_limits<double>::infinity()}});
    check(workbench.revision() == 1);

    const auto still = SdfLayer::CreateAnonymous("still.usda");
    check_succeeds(workbench, {OpenStage{still->GetIdentifier()}});
    check_succeeds(workbench, {SetPlaying{true}});
    workbench.advance(1);
    check(workbench.playing() && !workbench.animating() && workbench.time() == 0);
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("Usage: workbench_test <tests/fixtures/flat_shapes.usda>");
        declares_commands();
        opens(argv[1]);
        reports_composition_errors();
        selects(argv[1]);
        follows_changes(argv[1]);
        passes_time(argv[1]);
        std::cout << "Workbench test passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
