add_library(kumiusd_hydra STATIC scene_renderer.cpp)
target_include_directories(kumiusd_hydra PUBLIC "${PROJECT_SOURCE_DIR}/libs")
target_link_libraries(kumiusd_hydra PUBLIC gf hgi sdf usd PRIVATE cameraUtil glf hdx usdGeom usdImagingGL kumiusd_options)
# Hydra's headers instantiate the shared_ptr atomics that C++20 deprecates.
target_compile_definitions(kumiusd_hydra PRIVATE _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
