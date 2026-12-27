add_library(kumiusd_host_win32 STATIC file_dialog.cpp image_output.cpp presenter.cpp vulkan_support.cpp window.cpp)
target_include_directories(kumiusd_host_win32 PUBLIC "${PROJECT_SOURCE_DIR}/hosts")
target_link_libraries(kumiusd_host_win32
    PUBLIC kumihimo::core kumihimo::vulkan Vulkan::Vulkan
    PRIVATE ole32 shell32 windowscodecs kumiusd_options)
