add_library(nvmen_asset STATIC
    json.cpp
    base64.cpp
    gltf.cpp
    mesh_processing.cpp
    import.cpp)
target_include_directories(nvmen_asset PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(nvmen_asset PUBLIC nvmen_core nvmen_scene nvmen_animation)
target_compile_features(nvmen_asset PUBLIC cxx_std_20)
target_compile_options(nvmen_asset PRIVATE -Wall -Wextra -Wpedantic)
