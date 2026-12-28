// First, because hgiVulkan selects the platform's Vulkan declarations before it includes vulkan.h.
#pragma warning(push, 0)
#include <pxr/imaging/hgi/blitCmds.h>
#include <pxr/imaging/hgi/blitCmdsOps.h>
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

SampledImage::~SampledImage() {
    device_.hgi().DestroyTexture(&texture_);
    if (unencoded_) device_.hgi().DestroyTexture(&unencoded_);
}

VkImageView SampledImage::view() const { return vulkan(texture_).GetImageView(); }

void SampledImage::copy_from(const HgiTextureHandle& handle, Encoding encoding, VkQueryPool timestamps,
                             std::uint32_t first) {
    auto& source = vulkan(handle);
    auto& target = vulkan(texture_);
    if (source.GetDescriptor().dimensions != target.GetDescriptor().dimensions)
        throw std::logic_error("The copied texture has another extent");
    // A blit into an sRGB image encodes what it writes. Values that are to stay as they are go through an image without
    // an encoding, whose bytes are then copied.
    if (encoding == Encoding::display && !unencoded_) {
        auto info = target.GetDescriptor();
        info.debugName = "KumiUSD viewport, unencoded";
        info.format = HgiFormatUNorm8Vec4;
        unencoded_ = device_.hgi().CreateTexture(info);
        if (!unencoded_) throw std::runtime_error("Hgi did not create an image for the viewport");
    }
    auto& drawn_to = encoding == Encoding::display ? vulkan(unencoded_) : target;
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
    const auto prepare = [&](HgiVulkanTexture& image) {
        image.LayoutBarrier(commands, image.GetImageLayout(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT);
    };
    prepare(drawn_to);
    const auto width = std::int32_t(extent_.width), height = std::int32_t(extent_.height);
    VkImageBlit blit{};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {width, height, 1};
    blit.dstOffsets[0] = {0, height, 0};
    blit.dstOffsets[1] = {width, 0, 1};
    vkCmdBlitImage(commands->GetVulkanCommandBuffer(), source.GetImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   drawn_to.GetImage(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
    if (&drawn_to != &target) {
        prepare(target);
        drawn_to.LayoutBarrier(commands, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                               VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageCopy copy{};
        copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.extent = {extent_.width, extent_.height, 1};
        vkCmdCopyImage(commands->GetVulkanCommandBuffer(), drawn_to.GetImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       target.GetImage(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    }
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

std::vector<std::uint8_t> SampledImage::read() const {
    std::vector<std::uint8_t> pixels(bytes());
    HgiTextureGpuToCpuOp copy;
    copy.gpuSourceTexture = texture_;
    copy.cpuDestinationBuffer = pixels.data();
    copy.destinationBufferByteSize = pixels.size();
    auto& hgi = device_.hgi();
    // Orders this after the borrower's use of the image, and after the last write to the staging buffer, which Hgi
    // reuses. Hgi waited for that write, for a timeline semaphore, but the validation layer 1.3.290 does not see it.
    auto* queue = static_cast<HgiVulkan&>(hgi).GetPrimaryDevice()->GetCommandQueue();
    auto* waiting = queue->AcquireCommandBuffer();
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(waiting->GetVulkanCommandBuffer(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    queue->SubmitToQueue(waiting);
    const auto commands = hgi.CreateBlitCmds();
    commands->CopyTextureGpuToCpu(copy);
    hgi.SubmitCmds(commands.get(), HgiSubmitWaitTypeWaitUntilCompleted);
    for (std::size_t alpha = 3; alpha < pixels.size(); alpha += 4) pixels[alpha] = 255; // As view() reads it.
    return pixels;
}

} // namespace kumiusd::hgi_vulkan
