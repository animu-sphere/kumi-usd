add_executable(kumi-usd main.cpp application.cpp application/agents.cpp application/frame.cpp application/input.cpp
    application/measurements.cpp application/ui.cpp files.cpp frame_report.cpp options.cpp viewport.cpp utf8.manifest)
# The program's own checks and benchmarks, which its command line starts. They operate the same window as a person.
set(tests "${PROJECT_SOURCE_DIR}/tests/native")
target_sources(kumi-usd PRIVATE ${tests}/agent.cpp ${tests}/camera.cpp ${tests}/display.cpp ${tests}/expect.cpp
    ${tests}/input.cpp ${tests}/observations.cpp ${tests}/panels.cpp ${tests}/picking.cpp ${tests}/pixels.cpp
    ${tests}/renderer.cpp ${tests}/scene.cpp ${tests}/smoke.cpp ${tests}/splats.cpp ${tests}/stage.cpp
    ${tests}/window.cpp "${PROJECT_SOURCE_DIR}/benchmarks/native/benchmarks.cpp")
target_include_directories(kumi-usd PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(kumi-usd PRIVATE kumiusd_host_win32 kumiusd_hgi_vulkan kumiusd_hydra
    kumiusd_agent kumiusd_automation kumiusd_inspection kumiusd_ui hd hio kumihimo::fonts_builtin kumihimo::default_fonts kumiusd_options)
set_source_files_properties(main.cpp PROPERTIES COMPILE_DEFINITIONS KUMIUSD_VERSION="${PROJECT_VERSION}")

# Checks the views with what they import, and writes all of it beside the program, which reads it when it starts.
set(views views/agent.kumihimo views/camera_panel.kumihimo views/debug_flags.kumihimo views/inspector.kumihimo
    views/prims.kumihimo views/properties.kumihimo views/renderer_dialog.kumihimo views/scene.kumihimo
    views/timeline.kumihimo views/view_menu.kumihimo views/viewport.kumihimo views/window.kumihimo)
# What the views import. Only the install rule below needs these, since a file without a view is not checked by itself.
set(view_parts views/components/table.kumihimo
    views/inspector/composition_table.kumihimo views/inspector/layer_table.kumihimo
    views/inspector/metadata_table.kumihimo views/inspector/value_table.kumihimo
    views/inspector/variant_boxes.kumihimo
    views/window/application_menu.kumihimo views/window/panes.kumihimo views/window/prim_tree_menu.kumihimo
    views/window/status_bar.kumihimo)
file(GLOB_RECURSE present RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS views/*.kumihimo)
list(REMOVE_ITEM present ${views} ${view_parts})
if(present)
    message(FATAL_ERROR "These views are not listed, so they would not be installed: ${present}")
endif()
kumihimo_add_documents(kumi-usd ROOT views OUTPUT_DIRECTORY views FILES ${views})

# Kumihimo's shaders go there too, also when only they have changed.
set(shaders ${KUMIHIMO_VULKAN_PRIMITIVE_SHADERS})
list(TRANSFORM shaders REPLACE ".*/" "${CMAKE_CURRENT_BINARY_DIR}/shaders/")
add_custom_command(OUTPUT ${shaders}
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy ${KUMIHIMO_VULKAN_PRIMITIVE_SHADERS} "${CMAKE_CURRENT_BINARY_DIR}/shaders"
    DEPENDS ${KUMIHIMO_VULKAN_PRIMITIVE_SHADERS}
    VERBATIM)
add_custom_target(kumi-usd_shaders DEPENDS ${shaders})
add_dependencies(kumi-usd_shaders kumihimo_vulkan_shaders)
add_dependencies(kumi-usd kumi-usd_shaders)

# The program finds its views and shaders beside itself. OpenUSD, the renderers and the plugins are not installed.
install(TARGETS kumi-usd kumi-usd-mcp RUNTIME DESTINATION bin COMPONENT program)
foreach(view IN LISTS views view_parts) # In their directories, by which they import each other.
    cmake_path(GET view PARENT_PATH directory)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${view}" DESTINATION "bin/${directory}" COMPONENT program)
endforeach()
install(FILES ${shaders} DESTINATION bin/shaders COMPONENT program)
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md" DESTINATION share/kumi-usd
    COMPONENT program)

set(KUMIUSD_RUN_STAGE "${PROJECT_SOURCE_DIR}/tests/fixtures/flat_shapes.usda" CACHE FILEPATH
    "The stage that the run target opens")
set(KUMIUSD_RUN_RENDERER HdStormRendererPlugin CACHE STRING "The Hydra renderer that the run target uses")
set(environment ${KUMIUSD_RUNTIME_ENVIRONMENT} ${KUMIUSD_PLUGIN_ENVIRONMENT})
list(TRANSFORM environment PREPEND "--modify;")
add_custom_target(run COMMAND ${CMAKE_COMMAND} -E env ${environment}
        $<TARGET_FILE:kumi-usd> --renderer ${KUMIUSD_RUN_RENDERER} "${KUMIUSD_RUN_STAGE}"
    USES_TERMINAL COMMAND_EXPAND_LISTS VERBATIM)
add_dependencies(run kumi-usd)
