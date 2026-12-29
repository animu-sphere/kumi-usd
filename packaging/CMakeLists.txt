# The target `package` makes a zip that holds all that KumiUSD needs besides Windows and a Vulkan driver. Its parts are
# the install component `portable`, so that a plain install stays without them. docs/guides/build.md describes its use.
set(sdk "${PXR_CMAKE_DIR}")
set(merlin "${KUMIUSD_MERLIN_DIR}")
set(lotus "${KUMIUSD_LOTUS_DIR}")
set(splats "${KUMIUSD_SPLATS_DIR}")
set(portable COMPONENT portable EXCLUDE_FROM_ALL)
# OpenUSD's libraries need Python's, but KumiUSD never starts Python, so its modules are left out.
set(python "${Python3_RUNTIME_LIBRARY_DIRS}")
set(python_library "${python}/python${Python3_VERSION_MAJOR}${Python3_VERSION_MINOR}.dll")
set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
include(InstallRequiredSystemLibraries) # Visual C++'s, of the toolset in use.

# Before anything is copied: a missing directory would otherwise only be empty in the package. These are looked for when
# the package is made, because the renderers and the plugins can be installed after configuring.
set(required
    "${sdk}/lib/usd_hgiVulkan.dll" "${sdk}/lib/usd/plugInfo.json" "${sdk}/plugin/usd/plugInfo.json"
    "${sdk}/share/licenses/OpenUSD/LICENSE.txt" "${sdk}/share/licenses/oneTBB/third-party-programs.txt"
    "${python_library}" "${python}/LICENSE.txt"
    "${merlin}/lib/usd/hdMerlin/hdMerlin.dll" "${merlin}/lib/usd/hdMerlin/resources/plugInfo.json"
    "${merlin}/share/merlin/licenses"
    "${lotus}/lib/usd/hdLotus/hdLotus.dll" "${lotus}/lib/usd/hdLotus/resources/plugInfo.json"
    "${lotus}/share/licenses/LICENSE" "${splats}/share/doc/usd-3dgs-plugins")
foreach(format IN LISTS KUMIUSD_SPLAT_FORMATS)
    string(SUBSTRING ${format} 0 1 initial)
    string(SUBSTRING ${format} 1 -1 rest)
    string(TOUPPER ${initial} initial)
    list(APPEND required "${splats}/lib/libGaussian${initial}${rest}FileFormat.dll"
        "${splats}/plugin/resources/gaussian-${format}/plugInfo.json")
endforeach()
install(CODE "
    set(required [==[${required}]==])
    set(missing)
    foreach(part IN LISTS required)
        if(NOT EXISTS \"\${part}\")
            string(APPEND missing \"\\n  \${part}\")
        endif()
    endforeach()
    if(missing)
        message(FATAL_ERROR \"The package needs these, which tools/setup-openusd.ps1, tools/setup-merlin.ps1, \"
            \"tools/setup-lotus.ps1, tools/setup-3dgs.ps1 and the Python installer provide:\${missing}\")
    endif()
    if(NOT [==[${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}]==] MATCHES \"/vcruntime140[.]dll\")
        message(FATAL_ERROR \"The package needs the Visual C++ runtime, which CMake did not find. Use a CMake that \"
            \"knows this Visual Studio, and configure again.\")
    endif()" ${portable})

# OpenUSD looks for its plugins in usd/ and ../plugin/usd/ from the directory of its libraries. With these in bin/, both
# they and the program's other DLLs are found without PATH or any other variable. OpenUSD loads some of its libraries as
# plugins, so all are here, not only those that the program names.
install(DIRECTORY "${sdk}/lib/" DESTINATION bin ${portable} FILES_MATCHING PATTERN "*.dll"
    PATTERN "python" EXCLUDE PATTERN "usd" EXCLUDE PATTERN "cmake" EXCLUDE PATTERN "pkgconfig" EXCLUDE)
install(DIRECTORY "${sdk}/bin/" DESTINATION bin ${portable} FILES_MATCHING PATTERN "*.dll"
    PATTERN "tbbmalloc_proxy.dll" EXCLUDE)
install(DIRECTORY "${sdk}/lib/usd" DESTINATION bin ${portable})
install(DIRECTORY "${sdk}/plugin/usd" DESTINATION plugin ${portable} PATTERN "*.lib" EXCLUDE)
install(FILES "${python_library}" ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION bin ${portable})

# Plugins, where the plugInfo.json of plugin/usd includes them. Those for splats name ../../../lib for their DLL.
install(DIRECTORY "${merlin}/lib/usd/hdMerlin" DESTINATION plugin/usd ${portable} PATTERN "*.reflection.json" EXCLUDE)
install(DIRECTORY "${lotus}/lib/usd/hdLotus" DESTINATION plugin/usd ${portable})
install(DIRECTORY "${splats}/lib/" DESTINATION plugin/lib ${portable} FILES_MATCHING PATTERN "*.dll"
    PATTERN "cmake" EXCLUDE)
foreach(format IN LISTS KUMIUSD_SPLAT_FORMATS)
    install(DIRECTORY "${splats}/plugin/resources/gaussian-${format}/"
        DESTINATION plugin/usd/gaussian-${format}/resources ${portable})
endforeach()

# Licenses of what is above. Each part brings its own.
install(FILES README.txt DESTINATION . ${portable})
install(DIRECTORY "${sdk}/share/licenses/" DESTINATION licenses ${portable})
install(DIRECTORY "${merlin}/share/merlin/licenses/" DESTINATION licenses/HydraMerlin ${portable})
install(DIRECTORY "${lotus}/share/licenses/" DESTINATION licenses/HydraLotus ${portable})
install(DIRECTORY "${splats}/share/doc/usd-3dgs-plugins/" DESTINATION licenses/USD3DGSPlugins ${portable})
install(FILES "${kumihimo_SOURCE_DIR}/LICENSE" "${kumihimo_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION licenses/Kumihimo ${portable})
foreach(font IN ITEMS inter jetbrains-mono)
    install(FILES "${kumihimo_SOURCE_DIR}/third_party/fonts/${font}/OFL.txt" DESTINATION licenses/Kumihimo/${font}
        ${portable})
endforeach()
install(FILES "${python}/LICENSE.txt" DESTINATION licenses/Python ${portable})
configure_file(revision.cmake.in revision.cmake @ONLY)
install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/revision.cmake" ${portable})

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
