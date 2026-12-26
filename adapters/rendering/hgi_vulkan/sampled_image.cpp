// First, because hgiVulkan selects the platform's Vulkan declarations before it includes vulkan.h.
#pragma warning(push, 0)
#include <pxr/imaging/hgiVulkan/commandBuffer.h>
#include <pxr/imaging/hgiVulkan/hgi.h>
#include <pxr/imaging/hgiVulkan/texture.h>
#pragma warning(pop)
#include <hgi_vulkan/sampled_image.hpp>
#include <stdexcept>

PXR_NAMESPACE_USING_DIRECTIVE

namespace kumiusd::hgi_vulkan {

namespace {
HgiVulkanTexture& vulkan(const HgiTextureHandle& handle) { return *static_cast<HgiVulkanTexture*>(handle.Get()); }
} // namespace

SampledImage::SampledImage(Device& device, VkExtent2D extent) : device_(device), extent_(extent) {
    HgiTextureDesc info;
    info.debugName = "KumiUSD viewport";
    info.usage = HgiTextureUsageBitsShaderRead; // Hgi adds transfer usage to every image.
    info.format = HgiFormatUNorm8Vec4srgb;
    info.dimensions = {int(extent.width), int(extent.height), 1};
    info.componentMapping.a = HgiComponentSwizzleOne;
    texture_ = device_.hgi().CreateTexture(info);
    if (!texture_ || !view()) throw std::runtime_error("Hgi did not create the viewport's image");
}

SampledImage::~SampledImage() { device_.hgi().DestroyTexture(&texture_); }

VkImageView SampledImage::view() const { return vulkan(texture_).GetImageView(); }

void SampledImage::copy_from(const HgiTextureHandle& handle, VkQueryPool timestamps, std::uint32_t first) {
    auto& source = vulkan(handle);
    auto& target = vulkan(texture_);
    if (source.GetDescriptor().dimensions != target.GetDescriptor().dimensions)
        throw std::logic_error("The copied texture has another extent");
    // Recorded in Hgi's own command buffer, so Hgi keeps the source alive until the copy has completed.
    auto* queue = static_cast<HgiVulkan&>(device_.hgi()).GetPrimaryDevice()->GetCommandQueue();
    auto* commands = queue->AcquireCommandBuffer();
    const auto write_timestamp = [&](std::uint32_t query) {
        if (timestamps)
            vkCmdWriteTimestamp(commands->GetVulkanCommandBuffer(), VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, timestamps,
                                query);
    };
    write_timestamp(first);
    // LayoutBarrier also updates the layout that Hgi tracks. Hydra gets its texture back as it left it.
    const auto drawn = source.GetImageLayout();
    source.LayoutBarrier(commands, drawn, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_MEMORY_WRITE_BIT,
                         VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT);
    target.LayoutBarrier(commands, target.GetImageLayout(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                         VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT);
    const auto width = std::int32_t(extent_.width), height = std::int32_t(extent_.height);
    VkImageBlit blit{};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {width, height, 1};
    blit.dstOffsets[0] = {0, height, 0};
    blit.dstOffsets[1] = {width, 0, 1};
    vkCmdBlitImage(commands->GetVulkanCommandBuffer(), source.GetImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   target.GetImage(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
    source.LayoutBarrier(commands, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, drawn, 0,
                         VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    target.LayoutBarrier(commands, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    write_timestamp(first + 1);
    queue->SubmitToQueue(commands);
    // Hgi only queues submissions. They must reach the device's queue before the borrower's own.
    queue->Flush(HgiSubmitWaitTypeNoWait);
}

} // namespace kumiusd::hgi_vulkan
