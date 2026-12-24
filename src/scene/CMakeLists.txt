add_library(numen_scene STATIC
    registry.cpp
    number.cpp
    spatial.cpp
    camera.cpp
    light.cpp
    text.cpp
    prefab.cpp
    scene.cpp
    streaming.cpp)
target_include_directories(numen_scene PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(numen_scene PUBLIC numen_core)
target_compile_features(numen_scene PUBLIC cxx_std_20)
target_compile_options(numen_scene PRIVATE -Wall -Wextra -Wpedantic)
