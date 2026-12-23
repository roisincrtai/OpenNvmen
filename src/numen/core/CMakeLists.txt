add_library(numen_core INTERFACE)
target_include_directories(numen_core INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(numen_core INTERFACE cxx_std_20)
