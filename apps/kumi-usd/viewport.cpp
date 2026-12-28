#include "viewport.hpp"
#include <chrono>
#include <stdexcept>

namespace kumiusd {

namespace {

workbench::SettingValue setting_value(const pxr::VtValue& value) {
    if (value.IsHolding<bool>()) return value.UncheckedGet<bool>();
    if (value.IsHolding<float>()) return value.UncheckedGet<float>();
    if (value.IsHolding<std::string>()) return value.UncheckedGet<std::string>();
    return pxr::VtValue::Cast<int>(value).GetWithDefault<int>(); // Those without a sign can be too large for it.
}

} // namespace

Viewport::Viewport(hgi_vulkan::Device& hgi, const win32::VulkanDevice& device, pxr::UsdStageRefPtr stage,
                   const pxr::TfToken& renderer)
    : hgi_(hgi), device_(device), renderer_(renderer) {
    open(std::move(stage));
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    win32::require(vkCreateSampler(device_.device, &sampler, nullptr, &sampler_), "create the viewport's sampler");
}

void Viewport::open(pxr::UsdStageRefPtr stage) {
    // Frames in flight sample the slots' own images, and Hgi keeps what its commands use, so the old renderer can go
    // now. It goes first, so that the GPU does not have to hold both scenes.
    stage_ = std::move(stage);
    scene_.reset();
    scene_ = std::make_unique<hydra::SceneRenderer>(hgi_.hgi(), stage_, renderer_);
    start();
}

void Viewport::start() {
    last_slot_.reset();
    outputs_ = scene_->outputs();
    for (const auto& [key, value] : settings_[renderer_]) scene_->set(key, value);
    paused_ = stopped_ = false;
    ++instances_;
}

std::vector<workbench::RendererChoice> Viewport::choices() const {
    std::vector<workbench::RendererChoice> result;
    for (const auto& id : hydra::renderers()) result.push_back({id, hydra::display_name(id)});
    return result;
}

std::optional<std::string> Viewport::switch_to(const pxr::TfToken& id) {
    // The new one comes first, so that the old one can go on if it does not start. The GPU still never holds both
    // scenes, because the new one reads the stage only with its first image.
    try {
        scene_ = std::make_unique<hydra::SceneRenderer>(hgi_.hgi(), stage_, id);
    } catch (const std::exception& error) {
        return error.what();
    }
    renderer_ = id;
    start();
    return {};
}

std::vector<workbench::RendererSetting> Viewport::settings() const {
    std::vector<workbench::RendererSetting> result;
    for (const auto& setting : scene_->settings())
        result.push_back({setting.key, setting.name, setting_value(setting.initial), setting_value(setting.value)});
    return result;
}

bool Viewport::set(const pxr::TfToken& key, const workbench::SettingValue& value) {
    const auto converted = std::visit([](const auto& each) { return pxr::VtValue(each); }, value);
    if (!scene_->set(key, converted)) return false;
    settings_[renderer_][key] = converted;
    return true;
}

bool Viewport::pause(bool on) {
    if (!scene_->pause(on)) return false;
    paused_ = on;
    return true;
}

bool Viewport::stop(bool on) {
    if (!scene_->stop(on)) return false;
    stopped_ = on;
    return true;
}

Viewport::~Viewport() { vkDestroySampler(device_.device, sampler_, nullptr); }

kumihimo::ImageHandle Viewport::render(win32::Presenter& presenter, const win32::Presenter::Frame& frame,
                                       VkExtent2D extent, pxr::UsdTimeCode time, const hydra::View& view,
                                       const hydra::Display& display) {
    auto& image = images_[frame.slot];
    const kumihimo::ImageHandle handle{win32::Presenter::first_free_image + frame.slot};
    if (!image || image->extent().width != extent.width || image->extent().height != extent.height) {
        // The presenter waited for the last frame that sampled this image, so it can go now.
        if (image && !presenter.renderer().unbind_image(handle).empty())
            throw std::runtime_error("The viewport's image is still in use");
        image.reset();
        image.emplace(hgi_, extent);
        if (!presenter.renderer().bind_image(handle, image->view(), sampler_).empty())
            throw std::runtime_error("The viewport's image was not accepted");
    }
    const auto started = std::chrono::steady_clock::now();
    const auto color = scene_->render(int(extent.width), int(extent.height), time, view, display);
    cpu_render_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    if (!scene_->converged()) stopped_ = false; // It started again by itself.
    using Encoding = hgi_vulkan::SampledImage::Encoding;
    image->copy_from(color, display.output == pxr::TfToken("color") ? Encoding::linear : Encoding::display,
                     frame.copy.pool, frame.copy.first);
    last_slot_ = frame.slot;
    ++copies_.count;
    copies_.bytes += image->bytes();
    return handle;
}

std::optional<win32::Capture> Viewport::read() const {
    if (!last_slot_) return {};
    const auto& image = *images_[*last_slot_];
    return win32::Capture{image.extent(), image.read()};
}

} // namespace kumiusd
