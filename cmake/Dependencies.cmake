# Dependency pins. docs/reference/dependencies.md explains them; change both together.
set(KUMIUSD_KUMIHIMO_REVISION a50adf0d2f52e2795813b795f56ead7db11ad815)
set(KUMIUSD_PXR_VERSION 2608)

# The OpenUSD SDK and its plugins are built with this toolset, whose compilers have these versions.
if(NOT MSVC_VERSION GREATER_EQUAL 1930 OR NOT MSVC_VERSION LESS 1950)
    message(FATAL_ERROR "KumiUSD needs the MSVC toolset v143, as the OpenUSD SDK does, but the compiler is "
                        "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}. See docs/guides/build.md.")
endif()

# hgiVulkan's exported link interface names Vulkan::shaderc_combined, so the component must be found first.
find_package(Vulkan 1.4 REQUIRED COMPONENTS shaderc_combined)
# Likewise OpenGL::GL, which usdImagingGL links through garch. KumiUSD itself renders nothing with OpenGL.
find_package(OpenGL REQUIRED)

find_package(pxr CONFIG REQUIRED)
file(STRINGS "${PXR_INCLUDE_DIRS}/pxr/pxr.h" pxr_version REGEX "^#define PXR_VERSION [0-9]+")
if(NOT pxr_version MATCHES " ${KUMIUSD_PXR_VERSION}$")
    message(FATAL_ERROR "KumiUSD needs OpenUSD with PXR_VERSION ${KUMIUSD_PXR_VERSION}, found '${pxr_version}' in "
                        "${PXR_CMAKE_DIR}. Run tools/setup-openusd.ps1.")
endif()
if(NOT TARGET hgiVulkan)
    message(FATAL_ERROR "The OpenUSD SDK in ${PXR_CMAKE_DIR} was built without Vulkan. Run tools/setup-openusd.ps1.")
endif()
# The SDK holds Release libraries only; Debug would mix MSVC runtimes and iterator ABIs.
if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR "Debug" IN_LIST CMAKE_CONFIGURATION_TYPES)
    message(FATAL_ERROR "The OpenUSD SDK has no Debug libraries. Use Release or RelWithDebInfo.")
endif()

# Set FETCHCONTENT_SOURCE_DIR_KUMIHIMO to build against a local checkout instead.
include(FetchContent)
set(KUMIHIMO_BUILD_VULKAN ON CACHE BOOL "" FORCE)
set(KUMIHIMO_BUILD_TOOLS ON CACHE BOOL "" FORCE) # kumihimo_view, which checks our views in the build.
set(KUMIHIMO_BUILD_AGENT_RPC ON CACHE BOOL "" FORCE)
FetchContent_Declare(kumihimo
    GIT_REPOSITORY https://github.com/animu-sphere/kumihimo.git
    GIT_TAG ${KUMIUSD_KUMIHIMO_REVISION}
    EXCLUDE_FROM_ALL
    SYSTEM)
FetchContent_MakeAvailable(kumihimo)
