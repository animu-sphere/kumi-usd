add_library(kumiusd_hgi_vulkan STATIC device.cpp)
target_include_directories(kumiusd_hgi_vulkan PUBLIC "${PROJECT_SOURCE_DIR}/adapters/rendering")
target_link_libraries(kumiusd_hgi_vulkan PUBLIC Vulkan::Vulkan PRIVATE hgi hgiVulkan tf kumiusd_options)
