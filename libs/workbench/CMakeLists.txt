add_library(kumiusd_workbench STATIC camera.cpp prim_rows.cpp property_rows.cpp workbench.cpp)
target_link_libraries(kumiusd_workbench PUBLIC kumiusd_usd gf PRIVATE sdf usdGeom kumiusd_options)
