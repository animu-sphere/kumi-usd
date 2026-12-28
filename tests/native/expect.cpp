#include "expect.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>

namespace kumiusd::native {

void expect(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error("Smoke test: " + message);
}

void expect_no_errors(Application& app, const char* when) {
    // HgiVulkan 26.08 compiles compute shaders to SPIR-V 1.6, which states their size as LocalSizeId, but does not
    // enable the maintenance4 feature that this requires.
    constexpr auto local_size = "VUID-RuntimeSpirv-LocalSizeId-06434";
    // Storm copies the buffer of a selection that grows and then writes to the copy. HgiVulkan waits in between, for a
    // timeline semaphore. The validation layer 1.3.290 reports a hazard nevertheless, and 1.4.350 does not.
    const auto grows = [](const std::string& error) {
        return error.find("SYNC-HAZARD-WRITE-AFTER-WRITE") != std::string::npos &&
               error.find("HdStVBOSimpleMemoryManager::_SimpleBufferArray::Reallocate") != std::string::npos;
    };
    // To show the depth, OpenUSD reads each image back into the same buffer. It waits for the copy, and that layer again
    // does not see it.
    const auto reads_depth = [](const std::string& error) {
        const std::string copy = "command: vkCmdCopyImageToBuffer";
        const auto first = error.find(copy);
        return error.find("SYNC-HAZARD-WRITE-AFTER-WRITE") != std::string::npos && first != std::string::npos &&
               error.find(copy, first + 1) != std::string::npos;
    };
    // Storm resolves its depth from several samples, which Vulkan counts as output of color. Before OpenUSD samples that
    // image, HgiVulkan 26.08 waits for the depth tests only. The layer 1.4.350 sees this, and 1.3.290 does not.
    const auto resolves_depth = [](const std::string& error) {
        return error.find("WRITE_AFTER_WRITE hazard detected. vkCmdPipelineBarrier") != std::string::npos &&
               error.find("/AOVs/depth[") != std::string::npos &&
               error.find("by the attachment storeOp") != std::string::npos &&
               error.find("VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT") != std::string::npos;
    };
    bool clean = true;
    for (const auto& error : app.hgi.take_errors())
        if (error.find(local_size) == std::string::npos && !grows(error) && !reads_depth(error) &&
            !resolves_depth(error)) {
            std::cerr << error << '\n';
            clean = false;
        }
    expect(clean, std::string("OpenUSD or Vulkan validation reported errors ") + when);
}

void expect_validation(Application& app) {
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.minLod = 1; // Invalid: greater than maxLod.
    VkSampler sampler = VK_NULL_HANDLE;
    vkCreateSampler(app.device.device, &info, nullptr, &sampler);
    vkDestroySampler(app.device.device, sampler, nullptr);
    expect(!app.hgi.take_errors().empty(), "validation is off; set HGIVULKAN_DEBUG=1 and install the Khronos layer");
}

RendererTransfers merlin_transfers(const Application& app) {
    const auto transfers = RendererTransfers::read(app.viewport.statistics());
    expect(transfers.has_value(), "Merlin reports its transfers");
    return *transfers;
}

RendererTransfers check_merlin_transfers(const Application& app) {
    const auto transfers = merlin_transfers(app);
    expect(transfers.mode == "gpu-copy" && transfers.fallback == "none",
           "Merlin copies on the GPU, not by " + transfers.mode + " because of " + transfers.fallback);
    expect(transfers.cpu == std::array<std::uint64_t, 3>{}, "Merlin moves no image through the CPU");
    return transfers;
}

void check_merlin_copies(const Application& app, const RendererTransfers& before, std::uint64_t frames) {
    const auto after = check_merlin_transfers(app);
    const auto copies = after.copies - before.copies, bytes = after.copied_bytes - before.copied_bytes;
    const auto& extent = app.request.extent;
    std::cout << "Merlin: " << copies << " GPU copies, " << bytes << " bytes in " << frames << " frames of "
              << extent.width << " x " << extent.height << "; no CPU transfers\n";
    expect(copies == frames * 4 && bytes == copies * extent.width * extent.height * 4,
           "Merlin copies each output once in every frame");
}

} // namespace kumiusd::native
