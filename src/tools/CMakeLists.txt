add_executable(nvmen nvmen.cpp)
target_link_libraries(nvmen PRIVATE nvmen_control)
target_compile_options(nvmen PRIVATE -Wall -Wextra -Wpedantic)
nvmen_runnable(nvmen)
