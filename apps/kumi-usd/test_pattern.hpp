#pragma once

#include <win32/presenter.hpp>
#include <array>

namespace kumiusd {

// Stands in for a renderer until M0 connects Hydra: a sky, a ground band and an object that moves with `phase`,
// drawn on the GPU into one image per frame slot. No CPU copy of its pixels exists.
class TestPattern {
public:
    explicit TestPattern(const win32::VulkanDevice&);
    ~TestPattern(); // After the presenter, whose destructor waits for the last consumer.
    TestPattern(const TestPattern&) = delete;
    TestPattern& operator=(const TestPattern&) = delete;

    // Draws into the slot's image, reallocating it when the extent changed, and leaves it readable by fragment
    // shaders. Returns the handle it is bound to.
    kumihimo::ImageHandle render(win32::Presenter&, const win32::Presenter::Frame&, VkExtent2D, double phase);

    using Color = std::array<std::uint8_t, 3>;
    // The color at a position in [0, 1) of the image, for checking a capture.
    static Color expected(double x, double y, double phase);

private:
    struct Target {
        win32::Image image;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        VkExtent2D extent{};
    };
    void release(Target&);

    win32::VulkanDevice device_;
    VkRenderPass pass_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    std::array<Target, win32::Presenter::frames_in_flight> targets_;
};

} // namespace kumiusd
