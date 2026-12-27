cmake_minimum_required(VERSION 3.25)
project(KumiUSD LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "KumiUSD has a Windows x64 host only; see docs/reference/support-matrix.md.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
include(cmake/Dependencies.cmake)

add_library(kumiusd_options INTERFACE)
target_compile_definitions(kumiusd_options INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_compile_options(kumiusd_options INTERFACE /W4 /permissive- /utf-8)

add_subdirectory(libs/usd)
add_subdirectory(libs/workbench)
add_subdirectory(libs/ui)
add_subdirectory(libs/hydra)
add_subdirectory(hosts/win32)
add_subdirectory(adapters/rendering/hgi_vulkan)
add_subdirectory(apps/kumi-usd)
if(BUILD_TESTING)
    add_subdirectory(tests/workbench)
    add_subdirectory(tests/ui)
endif()
