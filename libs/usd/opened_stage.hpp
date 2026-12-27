#pragma once

#pragma warning(push, 0)
#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/weakBase.h>
#include <pxr/usd/usd/notice.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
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

// Owns a stage and notes what changed on it. Edits must come from the thread that uses this object.
class OpenedStage : public pxr::TfWeakBase {
public:
    // Opens a root layer with all payloads. Null when that fails. Appends OpenUSD's errors, and as warnings what is
    // wrong with a stage that opens anyway, such as a missing reference.
    // The stage is as on disk: layers that are still loaded, for example by another stage, are read again if their
    // files changed, which OpenUSD tells by modification times, on Windows in whole seconds. That discards unsaved edits to them, and changes the other stage too. If the root layer cannot be
    // read, no layer changes.
    static std::unique_ptr<OpenedStage> open(const std::string& path, std::vector<Diagnostic>&);

    explicit OpenedStage(pxr::UsdStageRefPtr);
    ~OpenedStage();
    OpenedStage(const OpenedStage&) = delete;
    OpenedStage& operator=(const OpenedStage&) = delete;

    const pxr::UsdStageRefPtr& stage() const { return stage_; }
    // What changed in content or composition since the last call, or nothing.
    std::optional<StageChanges> take_changes() { return std::exchange(changes_, std::nullopt); }

private:
    void on_changed(const pxr::UsdNotice::ObjectsChanged&); // Only records; see stage-session.md.

    pxr::UsdStageRefPtr stage_;
    pxr::TfNotice::Key notice_;
    std::optional<StageChanges> changes_;
};

// The file name extensions that OpenUSD and its plugins read, without dots. OpenUSD's own come first.
std::vector<std::string> stage_extensions();

} // namespace kumiusd::usd
