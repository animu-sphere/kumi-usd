#pragma once

#pragma warning(push, 0)
#include <pxr/pxr.h>
#pragma warning(pop)
#include <vulkan/vulkan.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

PXR_NAMESPACE_OPEN_SCOPE
class Hgi;
PXR_NAMESPACE_CLOSE_SCOPE

namespace kumiusd::hgi_vulkan {

// Owns the Hgi that Hydra renders with, and lends out the Vulkan device it created. Hgi submits to the same queue,
// so every submission, by Hgi or by a borrower, comes from the thread that owns this object.
//
// Hgi's own interface does not expose these handles; they come from hgiVulkan's installed headers.
class Device {
public:
    // Throws when OpenUSD has no working Vulkan Hgi, or when HGI_ENABLE_VULKAN=1 is missing from the environment.
    Device();
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    pxr::Hgi& hgi() const; // For Hydra to render with.
    VkInstance instance() const;
    VkPhysicalDevice physical_device() const;
    VkDevice device() const;
    VkQueue graphics_queue() const;
    std::uint32_t graphics_queue_family() const;

    // OpenUSD errors raised on any thread since the last call. With HGIVULKAN_DEBUG=1 in the environment they
    // include every Vulkan validation error on the device, whoever made the call.
    std::vector<std::string> take_errors();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace kumiusd::hgi_vulkan
