#include "viewport.hpp"
#include <chrono>
#include <stdexcept>

namespace kumiusd {

Viewport::Viewport(hgi_vulkan::Device& hgi, const win32::VulkanDevice& device, pxr::UsdStageRefPtr stage,
                   const pxr::TfToken& renderer)
    : hgi_(hgi), device_(device), renderer_(renderer) {
    open(std::move(stage));
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    win32::require(vkCreateSampler(device_.device, &sampler, nullptr, &sampler_), "create the viewport's sampler");
}

void Viewport::open(pxr::UsdStageRefPtr stage) {
    // Frames in flight sample the slots' own images, and Hgi keeps what its commands use, so the old renderer can go
    // now. It goes first, so that the GPU does not have to hold both scenes.
    last_slot_.reset();
    scene_.reset();
    scene_.emplace(hgi_.hgi(), std::move(stage), renderer_);
}

Viewport::~Viewport() { vkDestroySampler(device_.device, sampler_, nullptr); }

kumihimo::ImageHandle Viewport::render(win32::Presenter& presenter, const win32::Presenter::Frame& frame,
                                       VkExtent2D extent, pxr::UsdTimeCode time, const hydra::View& view,
                                       const hydra::Display& display) {
    auto& image = images_[frame.slot];
    const kumihimo::ImageHandle handle{win32::Presenter::first_free_image + frame.slot};
    if (!image || image->extent().width != extent.width || image->extent().height != extent.height) {
        // The presenter waited for the last frame that sampled this image, so it can go now.
        if (image && !presenter.renderer().unbind_image(handle).empty())
            throw std::runtime_error("The viewport's image is still in use");
        image.reset();
        image.emplace(hgi_, extent);
        if (!presenter.renderer().bind_image(handle, image->view(), sampler_).empty())
            throw std::runtime_error("The viewport's image was not accepted");
    }
    const auto started = std::chrono::steady_clock::now();
    const auto color = scene_->render(int(extent.width), int(extent.height), time, view, display);
    cpu_render_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    image->copy_from(color, frame.copy.pool, frame.copy.first);
    last_slot_ = frame.slot;
    ++copies_.count;
    copies_.bytes += image->bytes();
    return handle;
}

std::optional<win32::Capture> Viewport::read() const {
    if (!last_slot_) return {};
    const auto& image = *images_[*last_slot_];
    return win32::Capture{image.extent(), image.read()};
}

} // namespace kumiusd
