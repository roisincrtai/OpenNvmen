add_library(numen_control STATIC message.cpp socket.cpp server.cpp client.cpp)
target_include_directories(numen_control PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(numen_control PUBLIC cxx_std_20)
target_compile_options(numen_control PRIVATE -Wall -Wextra -Wpedantic)
