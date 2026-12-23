add_executable(numen_scene_tests scene_tests.cpp)
target_link_libraries(numen_scene_tests PRIVATE numen_scene)
target_compile_options(numen_scene_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.scene COMMAND numen_scene_tests)

add_executable(numen_scene_stress_tests stress_tests.cpp)
target_link_libraries(numen_scene_stress_tests PRIVATE numen_scene)
target_compile_options(numen_scene_stress_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.scene.stress COMMAND numen_scene_stress_tests)
