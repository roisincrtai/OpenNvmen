add_executable(numen_effects_tests effects_tests.cpp)
target_link_libraries(numen_effects_tests PRIVATE numen_effects)
target_compile_options(numen_effects_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.effects COMMAND numen_effects_tests)
