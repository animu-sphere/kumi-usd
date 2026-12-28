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
// A producer submits its images' work to the device's queue between begin() and end().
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

    // Two GPU timestamps, which a producer may write around the copy it makes for the UI. The pool is null when the
    // queue has no timestamps.
    struct CopyTimestamps {
        VkQueryPool pool = VK_NULL_HANDLE;
        std::uint32_t first = 0;
    };
    struct Frame {
        std::uint32_t slot = 0;
        CopyTimestamps copy;
    };
    // Where a completed frame spent its time, in milliseconds. CPU and GPU times overlap, so they do not add up. A GPU
    // time is empty when it was not measured.
    struct Timings {
        std::uint64_t frame = 0;       // As Counters::frames counted it.
        double cpu_fence_wait = 0;     // Until the GPU finished the last frame that used the slot.
        double cpu_swapchain_wait = 0; // To acquire a swapchain image, and in the call that presents it.
        double cpu_idle_wait = 0;      // For the whole device, which only recreating the swapchain does.
        // From begin() until all work submitted before end() is done, such as rendering. It is a span, not a load: it
        // includes the time in which the GPU waited for the CPU to submit that work.
        std::optional<double> gpu_producer;
        std::optional<double> gpu_copy;           // The part of it between the producer's CopyTimestamps.
        std::optional<double> gpu_swapchain_wait; // Until the swapchain image was free to draw into.
        std::optional<double> gpu_ui;             // Compositing, including a capture's readback.
    };
    struct Counters {
        std::uint64_t frames = 0;            // Presented.
        std::uint64_t swapchains = 0;        // Created.
        std::uint64_t glyph_uploads = 0;     // Atlas uploads; frames whose glyphs did not change add none.
        std::uint64_t capture_readbacks = 0; // Full-frame readbacks, which only a capture makes.
    };

    // `shaders` holds Kumihimo's primitive.*.spv artifacts. The rasterizer outlives the presenter. Without `vsync`,
    // frames are presented at once and may tear, to measure throughput; throws when the surface does not allow it.
    Presenter(const VulkanDevice&, HWND, const std::filesystem::path& shaders, kumihimo::GlyphRasterizer&,
              bool vsync = true);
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
    // The frame that begin() found completed: frames_in_flight frames before the one it started. Empty if there was
    // none.
    const std::optional<Timings>& completed() const { return completed_; }
    // For binding external images. Binding a handle that an unfinished frame uses is rejected.
    kumihimo::VulkanRenderer& renderer() { return *renderer_; }

private:
    struct GlyphPage {
        Image image;
        Buffer staging;
        kumihimo::ImageHandle handle;
    };
    struct Slot {
        VkCommandBuffer start = VK_NULL_HANDLE, before = VK_NULL_HANDLE, main = VK_NULL_HANDLE;
        VkSemaphore acquired = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkQueryPool timestamps = VK_NULL_HANDLE;
        std::uint64_t frame = 0;                      // The last frame it submitted.
        std::optional<Timings> timings;               // Of that frame, until begin() completes and reports it.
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
    void create_timestamps();
    void read_timestamps(Slot&, Timings&) const;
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
    VkPresentModeKHR present_mode_ = VK_PRESENT_MODE_FIFO_KHR;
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
    bool stale_ = true;       // The swapchain must be recreated.
    double timestamp_ms_ = 0; // Milliseconds per tick.
    std::uint64_t timestamp_mask_ = 0;
    Timings current_; // Of the frame between begin() and end().
    std::optional<Timings> completed_;
    Counters counters_;
};

} // namespace kumiusd::win32
