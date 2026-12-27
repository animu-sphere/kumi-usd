# Needs no window, GPU or Kumihimo.
add_executable(bounds_benchmark main.cpp)
target_link_libraries(bounds_benchmark PRIVATE kumiusd_workbench kumiusd_options)
