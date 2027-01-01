cmake_minimum_required(VERSION 3.25)

if(POLICY CMP0226)
    cmake_policy(SET CMP0226 NEW)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "Minimum macOS version")
endif()

project(OpenNvmen VERSION 0.1.0 LANGUAGES CXX)

if(APPLE)
    if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
        message(FATAL_ERROR "Open Nvmen builds with its cmake presets: cmake --preset default")
    endif()
    enable_language(Swift)
    list(APPEND CMAKE_Swift_IMPLICIT_LINK_LIBRARIES c++)
endif()

set(NVMEN_RUNNABLE_DIRECTORY "${CMAKE_SOURCE_DIR}/build/unsigned" CACHE PATH "Where the samples and tools are put")

function(nvmen_runnable target)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${NVMEN_RUNNABLE_DIRECTORY}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${NVMEN_RUNNABLE_DIRECTORY}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${NVMEN_RUNNABLE_DIRECTORY}/Debug"
        RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${NVMEN_RUNNABLE_DIRECTORY}/RelWithDebInfo"
        RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${NVMEN_RUNNABLE_DIRECTORY}/MinSizeRel"
        XCODE_ATTRIBUTE_SWIFT_VERSION "5.0"
        XCODE_ATTRIBUTE_SWIFT_INSTALL_MODULE NO
        XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
endfunction()

function(nvmen_app_icon target svg)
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

add_subdirectory(src/core)
add_subdirectory(src/physics)
add_subdirectory(src/navigation)
add_subdirectory(src/control)
add_subdirectory(src/procedural)
add_subdirectory(src/text)
add_subdirectory(src/render)
add_subdirectory(src/tools)
add_subdirectory(src/scene)
add_subdirectory(src/animation)
add_subdirectory(src/light)
add_subdirectory(src/asset)
add_subdirectory(src/audio)
add_subdirectory(src/effects)
if(APPLE)
    add_subdirectory(src/host/macos)
    add_subdirectory(src/audio/macos)
    add_subdirectory(samples/hello)
    add_subdirectory(samples/ocean)
    add_subdirectory(samples/soundscape)
    add_subdirectory(samples/resonance)
    add_subdirectory(samples/starfarer)
    add_subdirectory(samples/jurassic)
    add_subdirectory(samples/mountains)
    add_subdirectory(samples/alien-star)
    add_subdirectory(samples/battle-station)
    add_subdirectory(samples/machine-world)
    add_subdirectory(samples/star-battle)
    add_subdirectory(samples/lake)
    add_subdirectory(samples/volcano)
    add_subdirectory(samples/storm)
    add_subdirectory(samples/particles)
    add_subdirectory(samples/collision)
    add_subdirectory(samples/palace)
    add_subdirectory(samples/pharaoh)
    add_subdirectory(games)
endif()
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

if(APPLE)
    set(NVMEN_DIST_DIRECTORY "${CMAKE_SOURCE_DIR}/build/dist" CACHE PATH "Where nvmen_deploy and nvmen_sign put the signed apps")
    function(nvmen_apps directory output)
        set(apps ${${output}})
        get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
        foreach(target IN LISTS targets)
            get_target_property(bundle ${target} MACOSX_BUNDLE)
            get_target_property(identifier ${target} XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER)
            if(bundle AND identifier MATCHES "^org\\.opennvmen\\.")
                list(APPEND apps ${target})
            endif()
        endforeach()
        get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
        foreach(child IN LISTS children)
            nvmen_apps("${child}" apps)
        endforeach()
        set(${output} ${apps} PARENT_SCOPE)
    endfunction()
    set(nvmen_app_targets)
    nvmen_apps("${CMAKE_CURRENT_SOURCE_DIR}" nvmen_app_targets)
    add_custom_target(nvmen_deploy
        COMMAND "${PROJECT_SOURCE_DIR}/scripts/macos/deploy.sh"
                "${NVMEN_RUNNABLE_DIRECTORY}$<$<NOT:$<CONFIG:Release>>:/$<CONFIG>>" "${NVMEN_DIST_DIRECTORY}" "${PROJECT_VERSION}" ""
        USES_TERMINAL
        VERBATIM
    )
    add_custom_target(nvmen_sign
        COMMAND "${PROJECT_SOURCE_DIR}/scripts/macos/deploy.sh"
                "${NVMEN_RUNNABLE_DIRECTORY}$<$<NOT:$<CONFIG:Release>>:/$<CONFIG>>" "${NVMEN_DIST_DIRECTORY}" "${PROJECT_VERSION}" "" --apps-only
        USES_TERMINAL
        VERBATIM
    )
    if(nvmen_app_targets)
        add_dependencies(nvmen_deploy ${nvmen_app_targets})
        add_dependencies(nvmen_sign ${nvmen_app_targets})
    endif()
endif()
