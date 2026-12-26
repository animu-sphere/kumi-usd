#include "test_pattern.hpp"
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace kumiusd {

using win32::require;

namespace {
constexpr VkFormat format = VK_FORMAT_R8G8B8A8_SRGB;
constexpr double ground_top = 0.75, object_top = 0.3, object_size = 0.2;
double object_left(double phase) { return 0.4 + 0.3 * std::sin(phase * 2 * std::numbers::pi); }
} // namespace

TestPattern::TestPattern(const win32::VulkanDevice& device) : device_(device) {
    VkAttachmentDescription attachment{};
    attachment.format = format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkAttachmentReference reference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &reference;
    // The slot's fence already covers earlier sampling; the UI's fragment shader reads the result.
    const VkSubpassDependency dependency{0,
                                         VK_SUBPASS_EXTERNAL,
                                         VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                         VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                         VK_ACCESS_SHADER_READ_BIT,
                                         0};
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = info.subpassCount = info.dependencyCount = 1;
    info.pAttachments = &attachment;
    info.pSubpasses = &subpass;
    info.pDependencies = &dependency;
    require(vkCreateRenderPass(device_.device, &info, nullptr, &pass_), "create the pattern's render pass");
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    require(vkCreateSampler(device_.device, &sampler, nullptr, &sampler_), "create the pattern's sampler");
}

TestPattern::~TestPattern() {
    for (auto& target : targets_) release(target);
    vkDestroySampler(device_.device, sampler_, nullptr);
    vkDestroyRenderPass(device_.device, pass_, nullptr);
}

void TestPattern::release(Target& target) {
    vkDestroyFramebuffer(device_.device, target.framebuffer, nullptr);
    win32::destroy(device_, target.image);
    target = {};
}

kumihimo::ImageHandle TestPattern::render(win32::Presenter& presenter, const win32::Presenter::Frame& frame,
                                          VkExtent2D extent, double phase) {
    auto& target = targets_[frame.slot];
    const kumihimo::ImageHandle handle{win32::Presenter::first_free_image + frame.slot};
    if (extent.width != target.extent.width || extent.height != target.extent.height) {
        // The presenter waited for the last frame that sampled this image, so it can go now.
        if (target.framebuffer && !presenter.renderer().unbind_image(handle).empty())
            throw std::runtime_error("The pattern's image is still in use");
        release(target);
        target.extent = extent;
        target.image = win32::create_image(device_, extent, format,
                                           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        info.renderPass = pass_;
        info.attachmentCount = info.layers = 1;
        info.pAttachments = &target.image.view;
        info.width = extent.width;
        info.height = extent.height;
        require(vkCreateFramebuffer(device_.device, &info, nullptr, &target.framebuffer),
                "create the pattern's framebuffer");
        if (!presenter.renderer().bind_image(handle, target.image.view, sampler_).empty())
            throw std::runtime_error("The pattern's image was not accepted");
    }
    VkClearValue sky{};
    sky.color.float32[2] = sky.color.float32[3] = 1;
    VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    pass.renderPass = pass_;
    pass.framebuffer = target.framebuffer;
    pass.renderArea = {{0, 0}, extent};
    pass.clearValueCount = 1;
    pass.pClearValues = &sky;
    vkCmdBeginRenderPass(frame.commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
    const auto fill = [&](double left, double top, double right, double bottom, float red, float green) {
        const auto x = [&](double at) { return std::int32_t(at * extent.width); };
        const auto y = [&](double at) { return std::int32_t(at * extent.height); };
        VkClearAttachment color{VK_IMAGE_ASPECT_COLOR_BIT, 0, {}};
        color.clearValue.color = {{red, green, 0, 1}};
        const VkClearRect area{
            {{x(left), y(top)}, {std::uint32_t(x(right) - x(left)), std::uint32_t(y(bottom) - y(top))}}, 0, 1};
        if (area.rect.extent.width && area.rect.extent.height)
            vkCmdClearAttachments(frame.commands, 1, &color, 1, &area);
    };
    fill(0, ground_top, 1, 1, 0, 1);
    const auto left = object_left(phase);
    fill(left, object_top, left + object_size, object_top + object_size, 1, 1);
    vkCmdEndRenderPass(frame.commands);
    return handle;
}

TestPattern::Color TestPattern::expected(double x, double y, double phase) {
    const auto left = object_left(phase);
    if (x >= left && x < left + object_size && y >= object_top && y < object_top + object_size) return {255, 255, 0};
    if (y >= ground_top) return {0, 255, 0};
    return {0, 0, 255};
}

} // namespace kumiusd
