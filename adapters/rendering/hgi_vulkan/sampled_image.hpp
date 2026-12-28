#pragma once

#include <hgi_vulkan/device.hpp>
#pragma warning(push, 0)
#include <pxr/imaging/hgi/texture.h>
#pragma warning(pop)
#include <cstdint>
#include <vector>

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

    // Whether the values of a copied texture are linear, or already as they are to be shown.
    enum class Encoding { linear, display };

    // Copies a color texture of the same extent, turned upright (HgiVulkan renders upside down), and submits
    // the copy with everything queued in the Hgi. Work submitted to the queue afterwards finds the image in
    // SHADER_READ_ONLY_OPTIMAL, visible to fragment shaders. The source is safe to destroy through Hgi at once.
    // Unless `timestamps` is null, writes two of its queries, from `first`, before and after the copy.
    void copy_from(const pxr::HgiTextureHandle& source, Encoding, VkQueryPool timestamps = VK_NULL_HANDLE,
                   std::uint32_t first = 0);

    // The pixels of the last copy: tightly packed sRGB RGBA, top row first. Waits for the GPU. The image stays as it is
    // for the borrower.
    std::vector<std::uint8_t> read() const;

    VkImageView view() const; // Opaque: it reads alpha as one.
    VkExtent2D extent() const { return extent_; }
    std::uint64_t bytes() const { return std::uint64_t(extent_.width) * extent_.height * 4; } // Written by a copy.

private:
    Device& device_;
    VkExtent2D extent_;
    pxr::HgiTextureHandle texture_;
    pxr::HgiTextureHandle unencoded_; // For values that must not be encoded. Null before the first.
};

} // namespace kumiusd::hgi_vulkan
