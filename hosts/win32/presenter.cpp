#include <win32/presenter.hpp>
#include <vulkan/vulkan_win32.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>

namespace kumiusd::win32 {

namespace {
constexpr std::uint32_t glyph_pages = 16;

// The timestamps of a frame, in the order the GPU writes them.
enum Timestamp : std::uint32_t { started, copy_begin, copy_end, produced, acquired, composited, timestamp_count };

// Adds the time until it is destroyed.
class Stopwatch {
public:
    explicit Stopwatch(double& total) : total_(total) {}
    ~Stopwatch() { total_ += std::chrono::duration<double, std::milli>(Clock::now() - start_).count(); }
    Stopwatch(const Stopwatch&) = delete;
    Stopwatch& operator=(const Stopwatch&) = delete;

private:
    using Clock = std::chrono::steady_clock;
    double& total_;
    Clock::time_point start_ = Clock::now();
};

void require(const std::vector<kumihimo::Diagnostic>& diagnostics, const char* what) {
    if (diagnostics.empty()) return;
    std::string message = std::string("Kumihimo: ") + what + " was rejected";
    for (const auto& error : diagnostics) message += "\n  " + error.code + " at " + error.path + ": " + error.message;
    throw std::runtime_error(message);
}

std::vector<std::uint32_t> read_shader(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(file), {}};
    if (bytes.empty() || bytes.size() % 4) throw std::runtime_error("Cannot read shader " + path.string());
    std::vector<std::uint32_t> words(bytes.size() / 4);
    std::memcpy(words.data(), bytes.data(), bytes.size());
    return words;
}

void transition(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to,
                VkPipelineStageFlags source, VkAccessFlags written, VkPipelineStageFlags destination,
                VkAccessFlags read) {
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcAccessMask = written;
    barrier.dstAccessMask = read;
    vkCmdPipelineBarrier(commands, source, destination, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}
} // namespace

Presenter::Presenter(const VulkanDevice& device, HWND window, const std::filesystem::path& shaders,
                     kumihimo::GlyphRasterizer& rasterizer, bool vsync)
    : device_(device), window_(window), glyph_cache_(rasterizer) {
    try {
        VkWin32SurfaceCreateInfoKHR surface{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        surface.hinstance = GetModuleHandleW(nullptr);
        surface.hwnd = window;
        require(vkCreateWin32SurfaceKHR(device_.instance, &surface, nullptr, &surface_), "create the window surface");
        VkBool32 supported = VK_FALSE;
        require(
            vkGetPhysicalDeviceSurfaceSupportKHR(device_.physical_device, device_.queue_family, surface_, &supported),
            "query presentation support");
        if (!supported) throw std::runtime_error("The borrowed Vulkan queue cannot present to this window");
        std::uint32_t count = 0;
        require(vkGetPhysicalDeviceSurfaceFormatsKHR(device_.physical_device, surface_, &count, nullptr),
                "query surface formats");
        std::vector<VkSurfaceFormatKHR> formats(count);
        require(vkGetPhysicalDeviceSurfaceFormatsKHR(device_.physical_device, surface_, &count, formats.data()),
                "query surface formats");
        const auto found = std::find_if(formats.begin(), formats.end(), [](const VkSurfaceFormatKHR& format) {
            return format.format == VK_FORMAT_B8G8R8A8_SRGB && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        });
        if (found == formats.end()) throw std::runtime_error("The window has no BGRA8 sRGB surface format");
        format_ = *found;
        if (!vsync) {
            require(vkGetPhysicalDeviceSurfacePresentModesKHR(device_.physical_device, surface_, &count, nullptr),
                    "query present modes");
            std::vector<VkPresentModeKHR> modes(count);
            require(vkGetPhysicalDeviceSurfacePresentModesKHR(device_.physical_device, surface_, &count, modes.data()),
                    "query present modes");
            present_mode_ = VK_PRESENT_MODE_IMMEDIATE_KHR;
            if (std::find(modes.begin(), modes.end(), present_mode_) == modes.end())
                throw std::runtime_error("The window cannot present without vsync");
        }
        create_render_pass();

        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        require(vkCreateSampler(device_.device, &sampler, nullptr, &glyph_sampler_), "create the glyph sampler");

        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool.queueFamilyIndex = device_.queue_family;
        require(vkCreateCommandPool(device_.device, &pool, nullptr, &pool_), "create the command pool");
        for (auto& slot : slots_) {
            VkCommandBufferAllocateInfo commands{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            commands.commandPool = pool_;
            commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            commands.commandBufferCount = 1;
            require(vkAllocateCommandBuffers(device_.device, &commands, &slot.start), "allocate commands");
            require(vkAllocateCommandBuffers(device_.device, &commands, &slot.before), "allocate commands");
            require(vkAllocateCommandBuffers(device_.device, &commands, &slot.main), "allocate commands");
            const VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            require(vkCreateSemaphore(device_.device, &semaphore, nullptr, &slot.acquired), "create a semaphore");
            VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            require(vkCreateFence(device_.device, &fence, nullptr, &slot.fence), "create a fence");
        }

        create_timestamps();

        const auto vertex = read_shader(shaders / "primitive.vertex.spv");
        const auto fragment = read_shader(shaders / "primitive.fragment.spv");
        const auto image = read_shader(shaders / "primitive.image.spv");
        const auto batch = read_shader(shaders / "primitive.batch.spv");
        kumihimo::VulkanContext context;
        context.physical_device = device_.physical_device;
        context.device = device_.device;
        context.render_pass = pass_;
        context.format = format_.format;
        context.vertex_spirv = vertex;
        context.fragment_spirv = fragment;
        context.image_spirv = image;
        context.batch_vertex_spirv = batch;
        renderer_ = std::make_unique<kumihimo::VulkanRenderer>(context);
    } catch (...) {
        destroy();
        throw;
    }
}

Presenter::~Presenter() { destroy(); }

void Presenter::destroy() {
    vkDeviceWaitIdle(device_.device);
    if (renderer_) renderer_->retire(last_frame_);
    renderer_.reset();
    for (auto& slot : slots_) {
        clear_glyphs(slot);
        vkDestroySemaphore(device_.device, slot.acquired, nullptr);
        vkDestroyFence(device_.device, slot.fence, nullptr);
        vkDestroyQueryPool(device_.device, slot.timestamps, nullptr);
    }
    destroy_targets();
    vkDestroySwapchainKHR(device_.device, swapchain_, nullptr);
    vkDestroyCommandPool(device_.device, pool_, nullptr);
    vkDestroySampler(device_.device, glyph_sampler_, nullptr);
    vkDestroyRenderPass(device_.device, pass_, nullptr);
    vkDestroySurfaceKHR(device_.instance, surface_, nullptr);
}

void Presenter::create_timestamps() {
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device_.physical_device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device_.physical_device, &count, families.data());
    const auto bits = families.at(device_.queue_family).timestampValidBits;
    if (!bits) return;
    timestamp_mask_ = bits == 64 ? ~std::uint64_t(0) : (std::uint64_t(1) << bits) - 1;
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(device_.physical_device, &properties);
    timestamp_ms_ = double(properties.limits.timestampPeriod) / 1e6;
    VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    info.queryCount = timestamp_count;
    for (auto& slot : slots_)
        require(vkCreateQueryPool(device_.device, &info, nullptr, &slot.timestamps), "create timestamps");
}

void Presenter::read_timestamps(Slot& slot, Timings& timings) const {
    if (!slot.timestamps) return;
    struct Query {
        std::uint64_t ticks, available;
    };
    std::array<Query, timestamp_count> queries{};
    // The frame has completed, so what is not available was never written.
    const auto result =
        vkGetQueryPoolResults(device_.device, slot.timestamps, 0, timestamp_count, sizeof(queries), queries.data(),
                              sizeof(Query), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (result != VK_NOT_READY) require(result, "read timestamps");
    const auto between = [&](Timestamp from, Timestamp to) -> std::optional<double> {
        if (!queries[from].available || !queries[to].available) return std::nullopt;
        return double((queries[to].ticks - queries[from].ticks) & timestamp_mask_) * timestamp_ms_;
    };
    timings.gpu_producer = between(started, produced);
    timings.gpu_copy = between(copy_begin, copy_end);
    timings.gpu_swapchain_wait = between(produced, acquired);
    timings.gpu_ui = between(acquired, composited);
}

void Presenter::create_render_pass() {
    VkAttachmentDescription attachment{};
    attachment.format = format_.format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    const VkAttachmentReference reference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &reference;
    // The clear follows the acquire semaphore, which is waited at color output; a capture's copy follows the pass.
    const VkSubpassDependency dependencies[]{
        {VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0},
        {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
         VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0}};
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = 1;
    info.pAttachments = &attachment;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = std::uint32_t(std::size(dependencies));
    info.pDependencies = dependencies;
    require(vkCreateRenderPass(device_.device, &info, nullptr, &pass_), "create the render pass");
}

void Presenter::destroy_targets() {
    for (auto& target : targets_) {
        vkDestroyFramebuffer(device_.device, target.framebuffer, nullptr);
        vkDestroyImageView(device_.device, target.view, nullptr);
        vkDestroySemaphore(device_.device, target.rendered, nullptr);
    }
    targets_.clear();
}

bool Presenter::create_swapchain() {
    VkSurfaceCapabilitiesKHR capabilities;
    require(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device_.physical_device, surface_, &capabilities),
            "query surface capabilities");
    // Win32 always reports the client area here.
    if (!capabilities.currentExtent.width || !capabilities.currentExtent.height) return false;
    // No fence reports when presentation stopped using the old images and their semaphores.
    {
        const Stopwatch waiting(current_.cpu_idle_wait);
        require(vkDeviceWaitIdle(device_.device), "wait for the device");
    }
    renderer_->retire(last_frame_);
    destroy_targets();
    VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = surface_;
    info.minImageCount = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount) info.minImageCount = std::min(info.minImageCount, capabilities.maxImageCount);
    info.imageFormat = format_.format;
    info.imageColorSpace = format_.colorSpace;
    info.imageExtent = capabilities.currentExtent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = capabilities.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    info.presentMode = present_mode_;
    info.clipped = VK_TRUE;
    info.oldSwapchain = swapchain_;
    VkSwapchainKHR replacement;
    require(vkCreateSwapchainKHR(device_.device, &info, nullptr, &replacement), "create the swapchain");
    vkDestroySwapchainKHR(device_.device, swapchain_, nullptr);
    swapchain_ = replacement;
    extent_ = info.imageExtent;
    std::uint32_t count = 0;
    require(vkGetSwapchainImagesKHR(device_.device, swapchain_, &count, nullptr), "get swapchain images");
    std::vector<VkImage> images(count);
    require(vkGetSwapchainImagesKHR(device_.device, swapchain_, &count, images.data()), "get swapchain images");
    targets_.resize(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        auto& target = targets_[i];
        target.image = images[i];
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = target.image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format_.format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        require(vkCreateImageView(device_.device, &view, nullptr, &target.view), "create a swapchain view");
        VkFramebufferCreateInfo framebuffer{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        framebuffer.renderPass = pass_;
        framebuffer.attachmentCount = 1;
        framebuffer.pAttachments = &target.view;
        framebuffer.width = extent_.width;
        framebuffer.height = extent_.height;
        framebuffer.layers = 1;
        require(vkCreateFramebuffer(device_.device, &framebuffer, nullptr, &target.framebuffer),
                "create a framebuffer");
        const VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        require(vkCreateSemaphore(device_.device, &semaphore, nullptr, &target.rendered), "create a semaphore");
    }
    ++counters_.swapchains;
    stale_ = false;
    return true;
}

std::optional<Presenter::Frame> Presenter::begin() {
    RECT client{};
    GetClientRect(window_, &client);
    if (!client.right || !client.bottom) return std::nullopt;
    if (std::uint32_t(client.right) != extent_.width || std::uint32_t(client.bottom) != extent_.height) stale_ = true;

    auto& slot = slots_[slot_];
    current_ = {};
    {
        const Stopwatch waiting(current_.cpu_fence_wait);
        require(vkWaitForFences(device_.device, 1, &slot.fence, VK_TRUE, UINT64_MAX), "wait for a frame");
    }
    completed_ = std::exchange(slot.timings, std::nullopt);
    if (completed_) read_timestamps(slot, *completed_);
    // Frames complete in submission order on the one queue, so everything up to this slot's frame is done.
    renderer_->retire(slot.frame);
    for (;;) {
        if (stale_ && !create_swapchain()) return std::nullopt;
        VkResult result;
        {
            const Stopwatch waiting(current_.cpu_swapchain_wait);
            result =
                vkAcquireNextImageKHR(device_.device, swapchain_, UINT64_MAX, slot.acquired, VK_NULL_HANDLE, &target_);
        }
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            stale_ = true;
            continue;
        }
        if (result == VK_SUBOPTIMAL_KHR)
            stale_ = true; // Usable for this frame; replaced before the next.
        else
            require(result, "acquire a swapchain image");
        break;
    }
    VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    require(vkBeginCommandBuffer(slot.before, &info), "begin commands");
    require(vkBeginCommandBuffer(slot.main, &info), "begin commands");
    if (slot.timestamps) {
        // Submitted now, to come before the producer's work. The slot's fence covers it too, as it signals after
        // everything submitted earlier.
        require(vkBeginCommandBuffer(slot.start, &info), "begin commands");
        vkCmdResetQueryPool(slot.start, slot.timestamps, 0, timestamp_count);
        vkCmdWriteTimestamp(slot.start, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, slot.timestamps, started);
        require(vkEndCommandBuffer(slot.start), "end commands");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &slot.start;
        require(vkQueueSubmit(device_.queue, 1, &submit, VK_NULL_HANDLE), "submit a timestamp");
        vkCmdWriteTimestamp(slot.before, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, slot.timestamps, produced);
        // At the stage that waits for the swapchain image.
        vkCmdWriteTimestamp(slot.main, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, slot.timestamps, acquired);
    }
    return Frame{slot_, {slot.timestamps, copy_begin}};
}

void Presenter::clear_glyphs(Slot& slot) {
    for (auto& page : slot.pages) {
        if (renderer_) require(renderer_->unbind_image(page.handle), "unbinding a glyph page");
        win32::destroy(device_, page.image);
        win32::destroy(device_, page.staging);
    }
    slot.pages.clear();
    slot.glyphs.clear();
}

void Presenter::upload_glyphs(Slot& slot, std::vector<kumihimo::GlyphAtlasPage> glyphs) {
    if (glyphs == slot.glyphs) return;
    clear_glyphs(slot);
    for (const auto& source : glyphs) {
        auto& page = slot.pages.emplace_back();
        page.staging = create_buffer(device_, source.coverage.size() * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        auto* pixels = static_cast<std::uint8_t*>(page.staging.mapped);
        for (const auto coverage : source.coverage) {
            pixels[0] = pixels[1] = pixels[2] = 255;
            pixels[3] = coverage;
            pixels += 4;
        }
        page.image = create_image(device_, {source.size, source.size}, VK_FORMAT_R8G8B8A8_UNORM,
                                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        transition(slot.before, page.image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {source.size, source.size, 1};
        vkCmdCopyBufferToImage(slot.before, page.staging.buffer, page.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               1, &copy);
        transition(slot.before, page.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        page.handle = source.image;
        require(renderer_->bind_image(page.handle, page.image.view, glyph_sampler_), "binding a glyph page");
    }
    slot.glyphs = std::move(glyphs);
    ++counters_.glyph_uploads;
}

void Presenter::record_readback(VkCommandBuffer commands, VkImage image, VkBuffer buffer) const {
    transition(commands, image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
               VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent_.width, extent_.height, 1};
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
    transition(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
               VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
    VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, nullptr,
                         0, nullptr);
}

void Presenter::end(const kumihimo::UiDrawList& draw_list, kumihimo::Size logical_size, float scale, Capture* capture) {
    auto& slot = slots_[slot_];
    auto& target = targets_[target_];
    auto atlas = kumihimo::prepare_glyph_atlas(draw_list, glyph_cache_, scale, {1 + slot_ * glyph_pages},
                                               {.page_size = 256, .pages = glyph_pages});
    require(atlas.diagnostics, "preparing glyphs");
    upload_glyphs(slot, std::move(atlas.value->pages));

    VkClearValue clear{};
    clear.color.float32[3] = 1;
    VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    pass.renderPass = pass_;
    pass.framebuffer = target.framebuffer;
    pass.renderArea = {{0, 0}, extent_};
    pass.clearValueCount = 1;
    pass.pClearValues = &clear;
    vkCmdBeginRenderPass(slot.main, &pass, VK_SUBPASS_CONTENTS_INLINE);
    renderer_->set_target({.commands = slot.main, .extent = extent_, .layers = slot.before});
    require(renderer_->submit({last_frame_ + 1, logical_size, scale}, atlas.value->draw_list), "the UI frame");
    slot.frame = ++last_frame_;
    vkCmdEndRenderPass(slot.main);
    Buffer readback;
    const auto bytes = std::size_t(extent_.width) * extent_.height * 4;
    if (capture) {
        readback = create_buffer(device_, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        record_readback(slot.main, target.image, readback.buffer);
    }
    if (slot.timestamps)
        vkCmdWriteTimestamp(slot.main, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, slot.timestamps, composited);
    require(vkEndCommandBuffer(slot.before), "end commands");
    require(vkEndCommandBuffer(slot.main), "end commands");

    // Uploads need no swapchain image, so only the UI pass waits for one.
    const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submits[2]{{VK_STRUCTURE_TYPE_SUBMIT_INFO}, {VK_STRUCTURE_TYPE_SUBMIT_INFO}};
    submits[0].commandBufferCount = submits[1].commandBufferCount = 1;
    submits[0].pCommandBuffers = &slot.before;
    submits[1].pCommandBuffers = &slot.main;
    submits[1].waitSemaphoreCount = submits[1].signalSemaphoreCount = 1;
    submits[1].pWaitSemaphores = &slot.acquired;
    submits[1].pWaitDstStageMask = &wait_stage;
    submits[1].pSignalSemaphores = &target.rendered;
    require(vkResetFences(device_.device, 1, &slot.fence), "reset a fence");
    require(vkQueueSubmit(device_.queue, 2, submits, slot.fence), "submit a frame");

    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = present.swapchainCount = 1;
    present.pWaitSemaphores = &target.rendered;
    present.pSwapchains = &swapchain_;
    present.pImageIndices = &target_;
    VkResult presented;
    {
        const Stopwatch waiting(current_.cpu_swapchain_wait);
        presented = vkQueuePresentKHR(device_.queue, &present);
    }
    current_.frame = counters_.frames + 1;
    slot.timings = current_;
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR)
        stale_ = true;
    else
        require(presented, "present a frame");
    ++counters_.frames;
    slot_ = (slot_ + 1) % frames_in_flight;

    if (capture) {
        require(vkWaitForFences(device_.device, 1, &slot.fence, VK_TRUE, UINT64_MAX), "wait for a capture");
        capture->extent = extent_;
        capture->pixels.resize(bytes);
        std::memcpy(capture->pixels.data(), readback.mapped, bytes);
        for (std::size_t i = 0; i < bytes; i += 4) std::swap(capture->pixels[i], capture->pixels[i + 2]); // From BGRA.
        win32::destroy(device_, readback);
        ++counters_.capture_readbacks;
    }
}

} // namespace kumiusd::win32
