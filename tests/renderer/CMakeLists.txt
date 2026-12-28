# A Hydra renderer that improves its image in the background, and can be paused and stopped, which neither Storm nor Merlin
# can, and one that never starts. OpenUSD loads them at run time for a test.
add_library(kumiusd_test_renderer MODULE test_renderer.cpp)
target_link_libraries(kumiusd_test_renderer PRIVATE cameraUtil hd kumiusd_options)
target_compile_definitions(kumiusd_test_renderer PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
configure_file(plugInfo.json.in plugInfo.json.in @ONLY)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/plugin/plugInfo.json"
    INPUT "${CMAKE_CURRENT_BINARY_DIR}/plugInfo.json.in")
