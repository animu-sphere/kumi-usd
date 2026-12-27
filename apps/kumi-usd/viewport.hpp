#pragma once

#include <hgi_vulkan/sampled_image.hpp>
#include <hydra/scene_renderer.hpp>
#include <win32/presenter.hpp>
#include <array>
#include <optional>

namespace kumiusd {

// Shows what Hydra renders as an external texture: renders, copies the result into the frame slot's own image on the
// GPU, and binds that image to the UI's renderer.
class Viewport {
public:
    Viewport(hgi_vulkan::Device&, const win32::VulkanDevice&, pxr::UsdStageRefPtr, const pxr::TfToken& renderer);
    // Renders another stage from now on, with a new instance of the renderer. Call outside a frame.
    void open(pxr::UsdStageRefPtr);
    ~Viewport(); // After the presenter, whose destructor waits for the last consumer.
    Viewport(const Viewport&) = delete;
    Viewport& operator=(const Viewport&) = delete;

    // Call between the presenter's begin() and end(). Returns the handle that the slot's image is bound to.
    kumihimo::ImageHandle render(win32::Presenter&, const win32::Presenter::Frame&, VkExtent2D, pxr::UsdTimeCode,
                                 const hydra::View&, const hydra::Display&);
    // The last rendered image as a person sees it, without what the UI shows over it. Nothing before the first one.
    // Waits for the GPU, so it is for a person's request, not for every frame.
    std::optional<win32::Capture> read() const;

    // As the renderer's: what to highlight in the next frames, and what the last one shows at a position in it.
    void highlight(const pxr::SdfPathVector& paths) { scene_->highlight(paths); }
    std::optional<hydra::Hit> pick(double x, double y) { return scene_->pick(x, y); }

    // KumiUSD's own copies, on the GPU, from Hydra's color output to the UI's image. Cumulative.
    struct Copies {
        std::uint64_t count = 0, bytes = 0;
    };
    const Copies& copies() const { return copies_; }
    // CPU time of the last render through Hydra, in milliseconds, including any wait inside the renderer.
    double cpu_render() const { return cpu_render_; }

    bool converged() const { return scene_->converged(); }
    pxr::VtDictionary statistics() const { return scene_->statistics(); }

private:
    hgi_vulkan::Device& hgi_;
    win32::VulkanDevice device_;
    pxr::TfToken renderer_;
    std::optional<hydra::SceneRenderer> scene_; // Always there, except while open() replaces it.
    VkSampler sampler_ = VK_NULL_HANDLE;
    std::optional<std::uint32_t> last_slot_; // Of the last rendered image.
    Copies copies_;
    double cpu_render_ = 0;
    std::array<std::optional<hgi_vulkan::SampledImage>, win32::Presenter::frames_in_flight> images_;
};

} // namespace kumiusd
