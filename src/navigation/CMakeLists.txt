add_library(nvmen_navigation STATIC steering.cpp navmesh.cpp navmesh_build.cpp query.cpp crowd.cpp grid.cpp behaviour.cpp)
target_include_directories(nvmen_navigation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(nvmen_navigation PUBLIC nvmen_core)
target_compile_options(nvmen_navigation PRIVATE -Wall -Wextra -Wpedantic)
