# The target `package` makes a zip that holds all that KumiUSD needs besides Windows and a Vulkan driver. Its parts are
# the install component `portable`, so that a plain install stays without them. docs/guides/build.md describes its use.
set(sdk "${PXR_CMAKE_DIR}")
set(merlin "${PROJECT_SOURCE_DIR}/install/hydra-merlin")
set(splats "${PROJECT_SOURCE_DIR}/install/usd-3dgs-plugins")
set(portable COMPONENT portable EXCLUDE_FROM_ALL)

# Before anything is copied: a missing directory would otherwise only be empty in the package.
install(CODE "
    foreach(part IN ITEMS \"${merlin}/lib/usd/hdMerlin/hdMerlin.dll\" \"${splats}/lib/libGaussianPlyFileFormat.dll\")
        if(NOT EXISTS \"\${part}\")
            message(FATAL_ERROR \"The package needs \${part}. Run tools/setup-merlin.ps1 and tools/setup-3dgs.ps1.\")
        endif()
    endforeach()" ${portable})

# OpenUSD looks for its plugins in usd/ and ../plugin/usd/ from the directory of its libraries. With these in bin/, both
# they and the program's other DLLs are found without PATH or any other variable. OpenUSD loads some of its libraries as
# plugins, so all are here, not only those that the program names.
install(DIRECTORY "${sdk}/lib/" DESTINATION bin ${portable} FILES_MATCHING PATTERN "*.dll"
    PATTERN "python" EXCLUDE PATTERN "usd" EXCLUDE PATTERN "cmake" EXCLUDE PATTERN "pkgconfig" EXCLUDE)
install(DIRECTORY "${sdk}/bin/" DESTINATION bin ${portable} FILES_MATCHING PATTERN "*.dll"
    PATTERN "tbbmalloc_proxy.dll" EXCLUDE)
install(DIRECTORY "${sdk}/lib/usd" DESTINATION bin ${portable})
install(DIRECTORY "${sdk}/plugin/usd" DESTINATION plugin ${portable} PATTERN "*.lib" EXCLUDE)
# OpenUSD's libraries need this one, but KumiUSD never starts Python, so its modules are left out.
install(FILES "${_Python3_RUNTIME_LIBRARY_RELEASE}" DESTINATION bin ${portable})
set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
include(InstallRequiredSystemLibraries) # Visual C++'s, of the toolset in use.
install(FILES ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION bin ${portable})

# Plugins, where the plugInfo.json of plugin/usd includes them. Those for splats name ../../../lib for their DLL.
install(DIRECTORY "${merlin}/lib/usd/hdMerlin" DESTINATION plugin/usd ${portable} PATTERN "*.reflection.json" EXCLUDE)
install(DIRECTORY "${splats}/lib/" DESTINATION plugin/lib ${portable} FILES_MATCHING PATTERN "*.dll"
    PATTERN "cmake" EXCLUDE)
foreach(format IN ITEMS ply spz sog splat)
    install(DIRECTORY "${splats}/plugin/resources/gaussian-${format}/"
        DESTINATION plugin/usd/gaussian-${format}/resources ${portable})
endforeach()

# Licenses of what is above. Those that no part brings along are fetched.
install(FILES README.txt DESTINATION . ${portable})
install(FILES "${sdk}/LICENSE" DESTINATION licenses/MaterialX ${portable})
install(FILES "${sdk}/THIRD-PARTY.md" DESTINATION licenses/MaterialX ${portable})
install(DIRECTORY "${merlin}/share/merlin/licenses/" DESTINATION licenses/HydraMerlin ${portable})
install(DIRECTORY "${splats}/share/doc/usd-3dgs-plugins/" DESTINATION licenses/USD3DGSPlugins ${portable})
install(FILES "${kumihimo_SOURCE_DIR}/LICENSE" "${kumihimo_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION licenses/Kumihimo ${portable})
foreach(font IN ITEMS inter jetbrains-mono)
    install(FILES "${kumihimo_SOURCE_DIR}/third_party/fonts/${font}/OFL.txt" DESTINATION licenses/Kumihimo/${font}
        ${portable})
endforeach()
cmake_path(GET _Python3_RUNTIME_LIBRARY_RELEASE PARENT_PATH python)
install(FILES "${python}/LICENSE.txt" DESTINATION licenses/Python ${portable})
set(license_cache "${CMAKE_CURRENT_BINARY_DIR}/licenses")
configure_file(licenses.cmake.in licenses.cmake @ONLY)
install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/licenses.cmake" ${portable})

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME KumiUSD)
set(CPACK_PACKAGE_FILE_NAME KumiUSD-${PROJECT_VERSION}-windows-x64)
set(CPACK_PACKAGE_DIRECTORY "${PROJECT_SOURCE_DIR}/dist")
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_ALL program portable)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY ON)
set(CPACK_VERBATIM_VARIABLES ON)
include(CPack)
