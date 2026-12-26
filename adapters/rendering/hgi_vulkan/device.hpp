#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kumiusd::hgi_vulkan {

// Owns the Hgi that Hydra renders with, and lends out the Vulkan device it created. Hgi submits to the same queue,
// so every submission, by Hgi or by a borrower, comes from the thread that owns this object.
//
// Hgi's own interface does not expose these handles; they come from hgiVulkan's installed headers.
class Device {
public:
    Device(); // Throws when OpenUSD has no working Vulkan Hgi.
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    VkInstance instance() const;
    VkPhysicalDevice physical_device() const;
    VkDevice device() const;
    VkQueue graphics_queue() const;
    std::uint32_t graphics_queue_family() const;

    // OpenUSD errors raised on this thread since the last call. With HGIVULKAN_DEBUG=1 in the environment they
    // include every Vulkan validation error on the device, whoever made the call.
    std::vector<std::string> take_errors();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace kumiusd::hgi_vulkan
