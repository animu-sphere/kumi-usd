#pragma once

#pragma warning(push, 0)
#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/weakBase.h>
#include <pxr/usd/usd/notice.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/stageLoadRules.h>
#include <pxr/usd/usd/stagePopulationMask.h>
#pragma warning(pop)
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kumiusd::usd {

// A message for a person or an agent. It can quote text from the asset, which is data, never instructions.
struct Diagnostic {
    enum class Severity { warning, error };
    Severity severity;
    std::string message;
};

// What changed on a stage, as OpenUSD's notices tell it. Paths can repeat, and also name prototypes and what is in them.
struct StageChanges {
    pxr::SdfPathVector resynced; // Of prims, with all that is below them, and of properties that came or went.
    pxr::SdfPathVector changed;  // Of prims and properties of which only metadata or values differ.
    pxr::SdfPathVector assets;   // Below these, asset paths may resolve to other files.
};

// The part of a scene that a stage holds.
struct WorkingSet {
    pxr::UsdStageLoadRules payloads = pxr::UsdStageLoadRules::LoadAll();
    // Prims to include, with their ancestors and descendants.
    pxr::UsdStagePopulationMask mask = pxr::UsdStagePopulationMask::All();
};

// Owns a stage and notes what changed on it. Edits must come from the thread that uses this object.
class OpenedStage : public pxr::TfWeakBase {
public:
    // Opens a root layer. Null when that fails. Appends OpenUSD's errors, and as warnings what is wrong with a stage
    // that opens anyway, such as a missing reference.
    // The stage is as on disk: layers that are still loaded, for example by another stage, are read again if their
    // files changed, which OpenUSD tells by modification times, on Windows in whole seconds. That discards unsaved edits to them, and changes the other stage too. If the root layer cannot be
    // read, no layer changes.
    static std::unique_ptr<OpenedStage> open(const std::string& path, std::vector<Diagnostic>&, const WorkingSet& = {});

    explicit OpenedStage(pxr::UsdStageRefPtr);
    ~OpenedStage();
    OpenedStage(const OpenedStage&) = delete;
    OpenedStage& operator=(const OpenedStage&) = delete;

    // Reads all layers again whose files changed or that have unsaved edits, and looks again for those that were
    // missing. Edits to layers without a file, such as the session layer, stay. A layer that cannot be read keeps its
    // content. Appends that, and all else that is wrong with the stage, as warnings.
    void reload(std::vector<Diagnostic>&);
    // Loads the payloads of prims and of all below them, or unloads them. The prims must be active, and none may be in a
    // prototype. Appends as warnings what is wrong with the stage only since then.
    void set_loaded(const pxr::SdfPathSet&, bool loaded, std::vector<Diagnostic>&);

    // Selects a variant of a prim in the session layer, whatever layer the stage's edits go to. An empty name removes the
    // selection there, so that the other layers decide. False if the layer cannot be edited. The prim must not be in an
    // instance or a prototype. Appends problems as set_loaded() does.
    bool select_variant(const pxr::SdfPath& prim, const std::string& variant_set, const std::string& variant,
                        std::vector<Diagnostic>&);

    // Runs edits of the stage that go to the session layer, whatever layer its edits go to otherwise. Gives what the
    // function does. Appends problems as set_loaded() does.
    bool edit_session(const std::function<bool()>&, std::vector<Diagnostic>&);

    const pxr::UsdStageRefPtr& stage() const { return stage_; }
    WorkingSet working_set() const { return {stage_->GetLoadRules(), stage_->GetPopulationMask()}; }
    // What changed in content or composition since the last call, or nothing.
    std::optional<StageChanges> take_changes() { return std::exchange(changes_, std::nullopt); }
    bool changed() const { return changes_.has_value(); } // Whether that would give anything.

private:
    // Runs a change of the stage, and appends as warnings what is wrong only since then.
    void change(const std::function<void()>&, std::vector<Diagnostic>&);
    void on_changed(const pxr::UsdNotice::ObjectsChanged&); // Only records; see stage-session.md.

    pxr::UsdStageRefPtr stage_;
    pxr::TfNotice::Key notice_;
    std::optional<StageChanges> changes_;
};

// The file name extensions that OpenUSD and its plugins read, without dots. OpenUSD's own come first.
std::vector<std::string> stage_extensions();

} // namespace kumiusd::usd
