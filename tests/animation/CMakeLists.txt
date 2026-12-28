add_executable(nvmen_animation_tests animation_tests.cpp)
target_link_libraries(nvmen_animation_tests PRIVATE nvmen_animation)
target_compile_options(nvmen_animation_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.animation COMMAND nvmen_animation_tests)
