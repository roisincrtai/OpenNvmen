add_executable(nvmen_render_tests render_tests.cpp)
target_link_libraries(nvmen_render_tests PRIVATE nvmen_render)
target_compile_options(nvmen_render_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.render COMMAND nvmen_render_tests)

add_executable(nvmen_render_sprites_tests sprites_tests.cpp)
target_link_libraries(nvmen_render_sprites_tests PRIVATE nvmen_render)
target_compile_options(nvmen_render_sprites_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.render.sprites COMMAND nvmen_render_sprites_tests)

add_executable(nvmen_render_surface_tests surface_tests.cpp)
target_link_libraries(nvmen_render_surface_tests PRIVATE nvmen_render)
target_compile_options(nvmen_render_surface_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.render.surfaces COMMAND nvmen_render_surface_tests)
