// First, because hgiVulkan selects the platform's Vulkan declarations before it includes vulkan.h.
#pragma warning(push, 0)
#include <pxr/base/tf/errorMark.h>
#include <pxr/imaging/hgi/hgi.h>
#include <pxr/imaging/hgi/tokens.h>
#include <pxr/imaging/hgiVulkan/hgi.h>
#include <pxr/imaging/hgiVulkan/instance.h>
#pragma warning(pop)
#include <hgi_vulkan/device.hpp>
#include <stdexcept>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::hgi_vulkan {

struct Device::Impl {
    TfErrorMark errors;
    HgiUniquePtr hgi;
    HgiVulkan* vulkan = nullptr;
};

Device::Device() : impl_(std::make_unique<Impl>()) {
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

std::vector<std::string> Device::take_errors() {
    std::vector<std::string> messages;
    for (auto error = impl_->errors.GetBegin(); error != impl_->errors.GetEnd(); ++error)
        messages.push_back(error->GetCommentary());
    impl_->errors.Clear();
    return messages;
}

} // namespace kumiusd::hgi_vulkan
