add_library(numen_asset STATIC
    json.cpp
    base64.cpp
    gltf.cpp
    mesh_processing.cpp
    import.cpp)
target_include_directories(numen_asset PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(numen_asset PUBLIC numen_core numen_scene numen_animation)
target_compile_features(numen_asset PUBLIC cxx_std_20)
target_compile_options(numen_asset PRIVATE -Wall -Wextra -Wpedantic)
