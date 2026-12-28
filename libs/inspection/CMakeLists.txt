add_library(kumiusd_inspection STATIC diagnostic_log.cpp observer.cpp)
target_link_libraries(kumiusd_inspection PUBLIC kumiusd_workbench PRIVATE sdf usd usdGeom kumiusd_options)
