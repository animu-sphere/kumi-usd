#include <win32/vulkan_support.hpp>
#include <stdexcept>
#include <string>

namespace kumiusd::win32 {

void require(VkResult result, const char* what) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string("Vulkan: ") + what + " failed (" + std::to_string(int(result)) + ")");
}

std::uint32_t memory_type(VkPhysicalDevice physical, std::uint32_t type_bits, VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties properties;
    vkGetPhysicalDeviceMemoryProperties(physical, &properties);
    for (std::uint32_t i = 0; i < properties.memoryTypeCount; ++i)
        if ((type_bits & (1u << i)) && (properties.memoryTypes[i].propertyFlags & flags) == flags) return i;
    throw std::runtime_error("Vulkan: no suitable memory type");
}

namespace {
VkDeviceMemory allocate(const VulkanDevice& device, const VkMemoryRequirements& needs, VkMemoryPropertyFlags flags) {
    VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    info.allocationSize = needs.size;
    info.memoryTypeIndex = memory_type(device.physical_device, needs.memoryTypeBits, flags);
    VkDeviceMemory memory;
    require(vkAllocateMemory(device.device, &info, nullptr, &memory), "allocate memory");
    return memory;
}
} // namespace

Image create_image(const VulkanDevice& device, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage) {
    Image result;
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {extent.width, extent.height, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    require(vkCreateImage(device.device, &info, nullptr, &result.image), "create image");
    VkMemoryRequirements needs;
    vkGetImageMemoryRequirements(device.device, result.image, &needs);
    result.memory = allocate(device, needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    require(vkBindImageMemory(device.device, result.image, result.memory, 0), "bind image memory");
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = result.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    require(vkCreateImageView(device.device, &view, nullptr, &result.view), "create image view");
    return result;
}

void destroy(const VulkanDevice& device, Image& image) {
    vkDestroyImageView(device.device, image.view, nullptr);
    vkDestroyImage(device.device, image.image, nullptr);
    vkFreeMemory(device.device, image.memory, nullptr);
    image = {};
}

Buffer create_buffer(const VulkanDevice& device, VkDeviceSize size, VkBufferUsageFlags usage) {
    Buffer result;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    require(vkCreateBuffer(device.device, &info, nullptr, &result.buffer), "create buffer");
    VkMemoryRequirements needs;
    vkGetBufferMemoryRequirements(device.device, result.buffer, &needs);
    result.memory = allocate(device, needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    require(vkBindBufferMemory(device.device, result.buffer, result.memory, 0), "bind buffer memory");
    require(vkMapMemory(device.device, result.memory, 0, VK_WHOLE_SIZE, 0, &result.mapped), "map buffer");
    return result;
}

void destroy(const VulkanDevice& device, Buffer& buffer) {
    vkDestroyBuffer(device.device, buffer.buffer, nullptr);
    vkFreeMemory(device.device, buffer.memory, nullptr); // Also unmaps it.
    buffer = {};
}

} // namespace kumiusd::win32
