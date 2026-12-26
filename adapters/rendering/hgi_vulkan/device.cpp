// First, because hgiVulkan selects the platform's Vulkan declarations before it includes vulkan.h.
#pragma warning(push, 0)
#include <pxr/base/tf/diagnosticMgr.h>
#include <pxr/base/tf/getenv.h>
#include <pxr/imaging/hgi/hgi.h>
#include <pxr/imaging/hgi/tokens.h>
#include <pxr/imaging/hgiVulkan/hgi.h>
#include <pxr/imaging/hgiVulkan/instance.h>
#pragma warning(pop)
#include <hgi_vulkan/device.hpp>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::hgi_vulkan {

namespace {

// Collects the errors of every thread; Hydra compiles shaders on its own. What nobody took is printed at the end.
class ErrorLog final : public TfDiagnosticMgr::Delegate {
public:
    ErrorLog() { TfDiagnosticMgr::GetInstance().AddDelegate(this); }
    ~ErrorLog() override {
        TfDiagnosticMgr::GetInstance().RemoveDelegate(this);
        for (const auto& message : messages_) std::cerr << "OpenUSD error: " << message << '\n';
    }
    std::vector<std::string> take() {
        const std::lock_guard lock(mutex_);
        return std::exchange(messages_, {});
    }

private:
    void IssueError(const TfError& error) override {
        const std::lock_guard lock(mutex_);
        messages_.push_back(error.GetCommentary());
    }
    void IssueFatalError(const TfCallContext&, const std::string& message) override {
        std::cerr << "OpenUSD fatal error: " << message << '\n';
        _UnhandledAbort();
    }
    // A delegate replaces OpenUSD's own printing.
    void IssueWarning(const TfWarning& warning) override {
        std::cerr << "OpenUSD warning: " << warning.GetCommentary() << '\n';
    }
    void IssueStatus(const TfStatus&) override {}

    std::mutex mutex_;
    std::vector<std::string> messages_;
};

} // namespace

struct Device::Impl {
    ErrorLog errors; // First, so that it outlives the Hgi and hears its last errors.
    HgiUniquePtr hgi;
    HgiVulkan* vulkan = nullptr;
};

Device::Device() : impl_(std::make_unique<Impl>()) {
    // Before it creates a render delegate, OpenUSD 26.08 asks whether the platform's default Hgi works, whatever Hgi
    // the host passes (HdRendererPlugin::CreateDelegate). On Windows that is HgiGL, which fails without a current
    // OpenGL context. OpenUSD reads this setting while its libraries load, too early to set it from here.
    if (!TfGetenvBool("HGI_ENABLE_VULKAN", false))
        throw std::runtime_error("Set HGI_ENABLE_VULKAN=1 in the environment before starting KumiUSD; without it, "
                                 "OpenUSD does not let Storm render with Vulkan");
    // Created through OpenUSD's plugin registry, as a Hydra host would.
    impl_->hgi = Hgi::CreateNamedHgi(HgiTokens->Vulkan);
    impl_->vulkan = dynamic_cast<HgiVulkan*>(impl_->hgi.get());
    if (!impl_->vulkan || !impl_->vulkan->GetPrimaryDevice() || !device()) {
        std::string message = "OpenUSD did not create a Vulkan Hgi";
        for (const auto& error : take_errors()) message += "\n  " + error;
        throw std::runtime_error(message);
    }
}

Device::~Device() = default;

Hgi& Device::hgi() const { return *impl_->hgi; }
VkInstance Device::instance() const { return impl_->vulkan->GetVulkanInstance()->GetVulkanInstance(); }
VkPhysicalDevice Device::physical_device() const {
    return impl_->vulkan->GetPrimaryDevice()->GetVulkanPhysicalDevice();
}
VkDevice Device::device() const { return impl_->vulkan->GetPrimaryDevice()->GetVulkanDevice(); }
VkQueue Device::graphics_queue() const {
    return impl_->vulkan->GetPrimaryDevice()->GetCommandQueue()->GetVulkanGraphicsQueue();
}
std::uint32_t Device::graphics_queue_family() const {
    return impl_->vulkan->GetPrimaryDevice()->GetGfxQueueFamilyIndex();
}

std::vector<std::string> Device::take_errors() { return impl_->errors.take(); }

} // namespace kumiusd::hgi_vulkan
