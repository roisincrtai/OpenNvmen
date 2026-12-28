add_executable(nvmen_scene_tests scene_tests.cpp)
target_link_libraries(nvmen_scene_tests PRIVATE nvmen_scene)
target_compile_options(nvmen_scene_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.scene COMMAND nvmen_scene_tests)

add_executable(nvmen_scene_stress_tests stress_tests.cpp)
target_link_libraries(nvmen_scene_stress_tests PRIVATE nvmen_scene)
target_compile_options(nvmen_scene_stress_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.scene.stress COMMAND nvmen_scene_stress_tests)
