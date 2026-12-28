add_library(nvmen_control STATIC message.cpp socket.cpp server.cpp client.cpp)
target_include_directories(nvmen_control PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(nvmen_control PUBLIC cxx_std_20)
target_compile_options(nvmen_control PRIVATE -Wall -Wextra -Wpedantic)
