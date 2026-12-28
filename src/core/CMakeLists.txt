add_library(nvmen_core STATIC
    clock.cpp
    log.cpp
    name.cpp
    memory.cpp
    jobs.cpp
    value.cpp
    json.cpp
    reflect.cpp
    serialize.cpp
    files.cpp
    package.cpp
    status.cpp)
target_include_directories(nvmen_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(nvmen_core PUBLIC cxx_std_20)
target_compile_options(nvmen_core PRIVATE -Wall -Wextra -Wpedantic)
find_package(Threads REQUIRED)
target_link_libraries(nvmen_core PUBLIC Threads::Threads)
get_property(nvmen_core_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT nvmen_core_multi_config AND NOT CMAKE_BUILD_TYPE)
    target_compile_options(nvmen_core PRIVATE -O2)
endif()
