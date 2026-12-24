cmake_minimum_required(VERSION 3.25)

if(POLICY CMP0226)
    cmake_policy(SET CMP0226 NEW)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "Minimum macOS version")
endif()

project(OpenNumen VERSION 0.1.0 LANGUAGES CXX)

if(APPLE)
    if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
        message(FATAL_ERROR "Open Numen builds with its cmake presets: cmake --preset default")
    endif()
    enable_language(Swift)
    list(APPEND CMAKE_Swift_IMPLICIT_LINK_LIBRARIES c++)
endif()

set(NUMEN_RUNNABLE_DIRECTORY "${CMAKE_SOURCE_DIR}/build/unsigned" CACHE PATH "Where the examples and tools are put")

function(numen_runnable target)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${NUMEN_RUNNABLE_DIRECTORY}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${NUMEN_RUNNABLE_DIRECTORY}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${NUMEN_RUNNABLE_DIRECTORY}/Debug"
        RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${NUMEN_RUNNABLE_DIRECTORY}/RelWithDebInfo"
        RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${NUMEN_RUNNABLE_DIRECTORY}/MinSizeRel"
        XCODE_ATTRIBUTE_SWIFT_VERSION "5.0"
        XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
endfunction()

function(numen_app_icon target svg)
    cmake_path(ABSOLUTE_PATH svg BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    set(icon "${CMAKE_CURRENT_BINARY_DIR}/${target}/AppIcon.icon")
    configure_file("${svg}" "${icon}/Assets/icon.svg" COPYONLY)
    file(CONFIGURE OUTPUT "${icon}/icon.json" CONTENT [=[
{
  "groups" : [
    {
      "layers" : [
        {
          "image-name" : "icon.svg",
          "name" : "icon"
        }
      ]
    }
  ],
  "supported-platforms" : {
    "squares" : [
      "macOS"
    ]
  }
}
]=])
    target_sources(${target} PRIVATE "${icon}")
    set_source_files_properties("${icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(${target} PROPERTIES
        XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
endfunction()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(CTest)
endif()

add_subdirectory(src/numen/core)
add_subdirectory(src/numen/physics)
add_subdirectory(src/numen/navigation)
add_subdirectory(src/numen/control)
add_subdirectory(src/numen/procedural)
add_subdirectory(src/numen/render)
add_subdirectory(src/numen/tools)
add_subdirectory(src/numen/scene)
add_subdirectory(src/numen/animation)
add_subdirectory(src/numen/light)
add_subdirectory(src/numen/asset)
add_subdirectory(src/numen/audio)
add_subdirectory(src/numen/effects)
if(APPLE)
    add_subdirectory(src/numen/host/macos)
    add_subdirectory(src/numen/audio/macos)
    add_subdirectory(examples/hello)
    add_subdirectory(examples/ocean)
    add_subdirectory(examples/soundscape)
    add_subdirectory(examples/mountains)
    add_subdirectory(examples/alien-star)
    add_subdirectory(examples/battle-station)
    add_subdirectory(examples/machine-world)
    add_subdirectory(examples/star-battle)
    add_subdirectory(examples/lake)
    add_subdirectory(examples/volcano)
    add_subdirectory(examples/storm)
    add_subdirectory(examples/particles)
    add_subdirectory(examples/collision)
    add_subdirectory(examples/palace)
    add_subdirectory(examples/pharaoh)
    add_subdirectory(games)
endif()
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

if(APPLE)
    set(NUMEN_DIST_DIRECTORY "${CMAKE_SOURCE_DIR}/build/dist" CACHE PATH "Where numen_deploy and numen_sign put the signed apps")
    function(numen_apps directory output)
        set(apps ${${output}})
        get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
        foreach(target IN LISTS targets)
            get_target_property(bundle ${target} MACOSX_BUNDLE)
            get_target_property(identifier ${target} XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER)
            if(bundle AND identifier MATCHES "^org\\.opennumen\\.")
                list(APPEND apps ${target})
            endif()
        endforeach()
        get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
        foreach(child IN LISTS children)
            numen_apps("${child}" apps)
        endforeach()
        set(${output} ${apps} PARENT_SCOPE)
    endfunction()
    set(numen_app_targets)
    numen_apps("${CMAKE_CURRENT_SOURCE_DIR}" numen_app_targets)
    add_custom_target(numen_deploy
        COMMAND "${PROJECT_SOURCE_DIR}/scripts/macos/deploy.sh"
                "${NUMEN_RUNNABLE_DIRECTORY}$<$<NOT:$<CONFIG:Release>>:/$<CONFIG>>" "${NUMEN_DIST_DIRECTORY}" "${PROJECT_VERSION}" ""
        USES_TERMINAL
        VERBATIM
    )
    add_custom_target(numen_sign
        COMMAND "${PROJECT_SOURCE_DIR}/scripts/macos/deploy.sh"
                "${NUMEN_RUNNABLE_DIRECTORY}$<$<NOT:$<CONFIG:Release>>:/$<CONFIG>>" "${NUMEN_DIST_DIRECTORY}" "${PROJECT_VERSION}" "" --apps-only
        USES_TERMINAL
        VERBATIM
    )
    if(numen_app_targets)
        add_dependencies(numen_deploy ${numen_app_targets})
        add_dependencies(numen_sign ${numen_app_targets})
    endif()
endif()
