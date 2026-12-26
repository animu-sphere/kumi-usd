#include "viewport.hpp"
#pragma warning(push, 0)
#include <pxr/imaging/hgi/hgi.h>
#pragma warning(pop)
#include <stdexcept>

namespace kumiusd {

Viewport::Viewport(hgi_vulkan::Device& hgi, const win32::VulkanDevice& device, pxr::UsdStageRefPtr stage,
                   const pxr::SdfPath& camera, const pxr::TfToken& renderer)
    : hgi_(hgi), device_(device), scene_(hgi.hgi(), std::move(stage), camera, renderer) {
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    win32::require(vkCreateSampler(device_.device, &sampler, nullptr, &sampler_), "create the viewport's sampler");
}

Viewport::~Viewport() { vkDestroySampler(device_.device, sampler_, nullptr); }

kumihimo::ImageHandle Viewport::render(win32::Presenter& presenter, const win32::Presenter::Frame& frame,
                                       VkExtent2D extent, pxr::UsdTimeCode time) {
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
    // Lets Hgi notice which of its earlier commands have completed. It does so only at the end of a frame, after Merlin
    // has asked whether its previous copy is done, so without this Merlin never converges and a still scene is drawn
    // forever. Remove when https://github.com/animu-sphere/hydra-merlin/issues/225 is fixed.
    hgi_.hgi().StartFrame();
    hgi_.hgi().EndFrame();
    image->copy_from(scene_.render(int(extent.width), int(extent.height), time));
    return handle;
}

} // namespace kumiusd
