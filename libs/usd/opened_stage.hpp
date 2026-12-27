#pragma once

#pragma warning(push, 0)
#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/weakBase.h>
#include <pxr/usd/usd/notice.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <memory>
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

// Owns a stage and notes that it changed. Edits must come from the thread that uses this object.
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
    // Whether content or composition changed since the last call.
    bool take_changed() { return std::exchange(changed_, false); }

private:
    void on_changed(const pxr::UsdNotice::ObjectsChanged&) { changed_ = true; } // Only records; see stage-session.md.

    pxr::UsdStageRefPtr stage_;
    pxr::TfNotice::Key notice_;
    bool changed_ = false;
};

// The file name extensions that OpenUSD and its plugins read, without dots. OpenUSD's own come first.
std::vector<std::string> stage_extensions();

} // namespace kumiusd::usd
