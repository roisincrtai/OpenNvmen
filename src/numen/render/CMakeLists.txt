<<<<<<< HEAD
add_library(numen_render STATIC camera.cpp light.cpp mesh.cpp frame.cpp look.cpp space.cpp)
=======
add_library(numen_render STATIC camera.cpp light.cpp mesh.cpp frame.cpp sprites.cpp)
>>>>>>> 3d29101 (wip 2D)
target_include_directories(numen_render PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(numen_render PUBLIC numen_core numen_procedural)
target_compile_options(numen_render PRIVATE -Wall -Wextra -Wpedantic)
if(NOT CMAKE_BUILD_TYPE)
    target_compile_options(numen_render PRIVATE -O2)
endif()
