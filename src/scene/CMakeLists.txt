add_library(nvmen_scene STATIC
    registry.cpp
    number.cpp
    spatial.cpp
    camera.cpp
    light.cpp
    text.cpp
    prefab.cpp
    scene.cpp
    streaming.cpp)
target_include_directories(nvmen_scene PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(nvmen_scene PUBLIC nvmen_core)
target_compile_features(nvmen_scene PUBLIC cxx_std_20)
target_compile_options(nvmen_scene PRIVATE -Wall -Wextra -Wpedantic)
