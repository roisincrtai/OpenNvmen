add_library(nvmen_animation STATIC
    skeleton.cpp
    clip.cpp
    blend.cpp
    state_machine.cpp
    ik.cpp
    skinning.cpp)
target_include_directories(nvmen_animation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(nvmen_animation PUBLIC nvmen_core)
target_compile_features(nvmen_animation PUBLIC cxx_std_20)
target_compile_options(nvmen_animation PRIVATE -Wall -Wextra -Wpedantic)
