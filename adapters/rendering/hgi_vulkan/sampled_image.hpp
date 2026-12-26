#pragma once

#include <hgi_vulkan/device.hpp>
#pragma warning(push, 0)
#include <pxr/imaging/hgi/texture.h>
#pragma warning(pop)

namespace kumiusd::hgi_vulkan {

// An 8-bit sRGB image that a borrower of the device samples while Hydra already draws its next frame. Hydra draws
// every frame into one texture and may destroy it without knowing about the borrower, so the borrower is given a
// copy, made on the GPU.
//
// Hgi does not see the borrower's use of this image either: write or destroy it only after that use has completed.
class SampledImage {
public:
    SampledImage(Device&, VkExtent2D);
    ~SampledImage();
    SampledImage(const SampledImage&) = delete;
    SampledImage& operator=(const SampledImage&) = delete;

    // Copies a linear color texture of the same extent, turned upright (HgiVulkan renders upside down), and submits
    // the copy with everything queued in the Hgi. Work submitted to the queue afterwards finds the image in
    // SHADER_READ_ONLY_OPTIMAL, visible to fragment shaders. The source is safe to destroy through Hgi at once.
    void copy_from(const pxr::HgiTextureHandle& source);

    VkImageView view() const; // Opaque: it reads alpha as one.
    VkExtent2D extent() const { return extent_; }

private:
    Device& device_;
    VkExtent2D extent_;
    pxr::HgiTextureHandle texture_;
};

} // namespace kumiusd::hgi_vulkan
