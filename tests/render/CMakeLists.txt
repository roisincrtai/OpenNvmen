add_executable(numen_render_tests render_tests.cpp)
target_link_libraries(numen_render_tests PRIVATE numen_render)
target_compile_options(numen_render_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.render COMMAND numen_render_tests)

add_executable(numen_render_sprites_tests sprites_tests.cpp)
target_link_libraries(numen_render_sprites_tests PRIVATE numen_render)
target_compile_options(numen_render_sprites_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.render.sprites COMMAND numen_render_sprites_tests)

add_executable(numen_render_surface_tests surface_tests.cpp)
target_link_libraries(numen_render_surface_tests PRIVATE numen_render)
target_compile_options(numen_render_surface_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.render.surfaces COMMAND numen_render_surface_tests)
