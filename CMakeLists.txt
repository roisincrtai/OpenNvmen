cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "Minimum macOS version")
endif()

project(OpenNumen VERSION 0.1.0 LANGUAGES CXX)

if(APPLE)
    if(NOT CMAKE_GENERATOR MATCHES "Ninja|Xcode")
        message(FATAL_ERROR "Open Numen builds its Swift parts with Ninja or Xcode: cmake -S . -B build -G Ninja")
    endif()
    enable_language(Swift)
    list(APPEND CMAKE_Swift_IMPLICIT_LINK_LIBRARIES c++)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(CTest)
endif()

add_subdirectory(src/numen/core)
add_subdirectory(src/numen/control)
add_subdirectory(src/numen/tools)
if(APPLE)
    add_subdirectory(src/numen/host/macos)
    add_subdirectory(examples/hello)
endif()
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
