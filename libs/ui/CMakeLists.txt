add_library(kumiusd_ui STATIC agent_panel.cpp camera_input.cpp debug_flags_dialog.cpp dispatch.cpp heads_up.cpp inspector_panel.cpp pick_input.cpp prim_panel.cpp
    property_panel.cpp renderer_dialog.cpp scene_panel.cpp timeline_panel.cpp view_menu.cpp)
target_link_libraries(kumiusd_ui PUBLIC kumiusd_workbench kumiusd_hydra_scene kumihimo::core PRIVATE kumiusd_options)
