#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

namespace kumiusd::win32 {

// A Vulkan device the host borrows. Its owner outlives every object made on it, and all submissions to `queue`
// come from one thread.
struct VulkanDevice {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE; // Supports graphics and presentation.
    std::uint32_t queue_family = 0;
};

// Throws std::runtime_error naming `what` unless the result is VK_SUCCESS.
void require(VkResult, const char* what);

std::uint32_t memory_type(VkPhysicalDevice, std::uint32_t type_bits, VkMemoryPropertyFlags);

// A device-local 2D color image with its view. Destroy it only after its last consumer completed.
struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};
Image create_image(const VulkanDevice&, VkExtent2D, VkFormat, VkImageUsageFlags);
void destroy(const VulkanDevice&, Image&);

// A host-visible, coherent buffer that stays mapped.
struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void* mapped = nullptr;
};
Buffer create_buffer(const VulkanDevice&, VkDeviceSize, VkBufferUsageFlags);
void destroy(const VulkanDevice&, Buffer&);

} // namespace kumiusd::win32
