#pragma once

#include <win32/vulkan_support.hpp>
#include <kumihimo/render/glyph_atlas.hpp>
#include <kumihimo/vulkan/renderer.hpp>
#include <windows.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace kumiusd::win32 {

// Pixels of a presented frame: tightly packed 8-bit sRGB RGBA, top row first.
struct Capture {
    VkExtent2D extent{};
    std::vector<std::uint8_t> pixels;
};

// Composites a Kumihimo frame, with the external textures it shows, into a window's swapchain on a borrowed device.
//
// A frame slot is reused only after its fence signals, which covers every consumer of what the slot recorded. So a
// producer that keeps one image per slot may write, resize or destroy the image of the slot begin() returns.
// Ordinary frames wait for that fence and the swapchain only. Recreating the swapchain, for a resize, waits for the
// device to become idle.
class Presenter {
public:
    static constexpr std::uint32_t frames_in_flight = 2;
    // Image handles from here on are free for external textures; the glyph atlas uses those below.
    static constexpr std::uint32_t first_free_image = 1 + 16 * frames_in_flight;

    struct Frame {
        VkCommandBuffer commands = VK_NULL_HANDLE; // Outside any render pass; executes before the UI samples images.
        std::uint32_t slot = 0;
    };
    struct Counters {
        std::uint64_t frames = 0;            // Presented.
        std::uint64_t swapchains = 0;        // Created.
        std::uint64_t glyph_uploads = 0;     // Atlas uploads; frames whose glyphs did not change add none.
        std::uint64_t capture_readbacks = 0; // Full-frame readbacks, which only a capture makes.
    };

    // `shaders` holds Kumihimo's primitive.*.spv artifacts. The rasterizer outlives the presenter.
    Presenter(const VulkanDevice&, HWND, const std::filesystem::path& shaders, kumihimo::GlyphRasterizer&);
    ~Presenter(); // Waits for the device to become idle.
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;

    // Starts a frame, recreating the swapchain when the window's size changed. Empty when the window has no area.
    // After it returns a frame, extent() is final and end() must follow.
    std::optional<Frame> begin();
    // Draws and presents the frame. With `capture`, also reads it back, which waits for the GPU.
    void end(const kumihimo::UiDrawList&, kumihimo::Size logical_size, float scale, Capture* capture = nullptr);

    VkExtent2D extent() const { return extent_; }
    const Counters& counters() const { return counters_; }
    // For binding external images. Binding a handle that an unfinished frame uses is rejected.
    kumihimo::VulkanRenderer& renderer() { return *renderer_; }

private:
    struct GlyphPage {
        Image image;
        Buffer staging;
        kumihimo::ImageHandle handle;
    };
    struct Slot {
        VkCommandBuffer before = VK_NULL_HANDLE, main = VK_NULL_HANDLE;
        VkSemaphore acquired = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        std::uint64_t frame = 0;                      // The last frame it submitted.
        std::vector<kumihimo::GlyphAtlasPage> glyphs; // What `pages` holds.
        std::vector<GlyphPage> pages;
    };
    struct Target {
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        VkSemaphore rendered = VK_NULL_HANDLE;
    };

    void destroy();
    void create_render_pass();
    bool create_swapchain(); // False when the window has no area.
    void destroy_targets();
    void clear_glyphs(Slot&);
    void upload_glyphs(Slot&, std::vector<kumihimo::GlyphAtlasPage>);
    void record_readback(VkCommandBuffer, VkImage, VkBuffer) const;

    VulkanDevice device_;
    HWND window_;
    kumihimo::GlyphCache glyph_cache_;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkSurfaceFormatKHR format_{};
    VkRenderPass pass_ = VK_NULL_HANDLE;
    VkSampler glyph_sampler_ = VK_NULL_HANDLE;
    VkCommandPool pool_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    std::vector<Target> targets_;
    std::array<Slot, frames_in_flight> slots_;
    std::unique_ptr<kumihimo::VulkanRenderer> renderer_;
    std::uint32_t slot_ = 0, target_ = 0;
    std::uint64_t last_frame_ = 0;
    bool stale_ = true; // The swapchain must be recreated.
    Counters counters_;
};

} // namespace kumiusd::win32
