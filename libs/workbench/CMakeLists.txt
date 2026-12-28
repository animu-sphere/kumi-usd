add_library(kumiusd_workbench STATIC camera.cpp composition_rows.cpp debug_flags.cpp display.cpp picking.cpp
    prim_rows.cpp property_rows.cpp stage_bounds.cpp subtree_counts.cpp value_rows.cpp value_text.cpp workbench.cpp
    commands/camera.cpp commands/debug_flags.cpp commands/display.cpp commands/renderer.cpp commands/selection.cpp
    commands/stage.cpp commands/timeline.cpp)
target_link_libraries(kumiusd_workbench PUBLIC kumiusd_usd gf sdf vt PRIVATE ar kind pcp ts usdGeom usdShade work kumiusd_options)
