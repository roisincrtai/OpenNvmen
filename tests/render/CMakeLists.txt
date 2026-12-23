add_executable(numen_render_tests render_tests.cpp)
target_link_libraries(numen_render_tests PRIVATE numen_render)
target_compile_options(numen_render_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.render COMMAND numen_render_tests)
