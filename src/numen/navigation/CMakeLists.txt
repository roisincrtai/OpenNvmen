add_library(numen_navigation STATIC steering.cpp navmesh.cpp navmesh_build.cpp query.cpp crowd.cpp grid.cpp behaviour.cpp)
target_include_directories(numen_navigation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(numen_navigation PUBLIC numen_core)
target_compile_options(numen_navigation PRIVATE -Wall -Wextra -Wpedantic)
