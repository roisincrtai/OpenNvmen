add_executable(numen numen.cpp)
target_link_libraries(numen PRIVATE numen_control)
target_compile_options(numen PRIVATE -Wall -Wextra -Wpedantic)
numen_runnable(numen)
