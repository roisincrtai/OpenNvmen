add_executable(nvmen_text_tests text_tests.cpp)
target_link_libraries(nvmen_text_tests PRIVATE nvmen_text)
target_compile_options(nvmen_text_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.text COMMAND nvmen_text_tests)
