add_library(numen_animation STATIC
    skeleton.cpp
    clip.cpp
    blend.cpp
    state_machine.cpp
    ik.cpp
    skinning.cpp)
target_include_directories(numen_animation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(numen_animation PUBLIC numen_core)
target_compile_features(numen_animation PUBLIC cxx_std_20)
target_compile_options(numen_animation PRIVATE -Wall -Wextra -Wpedantic)
