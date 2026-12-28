# Reads what Hydra passes to renderers. Apart from the renderer, because it needs neither a GPU nor UsdImaging.
add_library(kumiusd_hydra_scene STATIC scene_indices.cpp)
target_include_directories(kumiusd_hydra_scene PUBLIC "${PROJECT_SOURCE_DIR}/libs")
target_link_libraries(kumiusd_hydra_scene PUBLIC sdf tf vt PRIVATE hd kumiusd_options)
target_compile_definitions(kumiusd_hydra_scene PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)

add_library(kumiusd_hydra STATIC scene_renderer.cpp)
target_include_directories(kumiusd_hydra PUBLIC "${PROJECT_SOURCE_DIR}/libs")
target_link_libraries(kumiusd_hydra PUBLIC gf hgi sdf usd vt PRIVATE cameraUtil glf hdx usdGeom usdImagingGL kumiusd_options)
# Hydra's headers instantiate the shared_ptr atomics that C++20 deprecates.
target_compile_definitions(kumiusd_hydra PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
