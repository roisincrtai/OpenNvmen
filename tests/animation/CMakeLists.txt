add_executable(numen_animation_tests animation_tests.cpp)
target_link_libraries(numen_animation_tests PRIVATE numen_animation)
target_compile_options(numen_animation_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.animation COMMAND numen_animation_tests)
