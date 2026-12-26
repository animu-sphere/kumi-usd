#include <usd/opened_stage.hpp>
#pragma warning(push, 0)
#include <pxr/base/tf/errorMark.h>
#include <pxr/usd/pcp/errors.h>
#pragma warning(pop)

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::usd {

std::unique_ptr<OpenedStage> OpenedStage::open(const std::string& path, std::vector<Diagnostic>& diagnostics) {
    TfErrorMark errors;
    auto stage = UsdStage::Open(path);
    for (const auto& error : errors) diagnostics.push_back({Diagnostic::Severity::error, error.GetCommentary()});
    errors.Clear(); // The caller has them now.
    if (!stage) return nullptr;
    for (const auto& error : stage->GetCompositionErrors())
        diagnostics.push_back({Diagnostic::Severity::warning, error->ToString()});
    return std::make_unique<OpenedStage>(std::move(stage));
}

OpenedStage::OpenedStage(UsdStageRefPtr stage)
    : stage_(std::move(stage)),
      notice_(TfNotice::Register(TfCreateWeakPtr(this), &OpenedStage::on_changed, UsdStageWeakPtr(stage_))) {}

OpenedStage::~OpenedStage() { TfNotice::Revoke(notice_); }

} // namespace kumiusd::usd
