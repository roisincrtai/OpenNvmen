if(NOT TARGET nxformat)
    set(NXMPEG_BUILD_NXPLAYER OFF CACHE BOOL "Build the nxplayer macOS app")
    set(BUILD_TESTING OFF)
    add_subdirectory("${PROJECT_SOURCE_DIR}/submodules/nxmpeg" "${PROJECT_BINARY_DIR}/submodules/nxmpeg")
endif()

add_library(numen_audio STATIC
    dsp.cpp
    spatial.cpp
    binaural.cpp
    space.cpp
    thunder.cpp
    sound.cpp
    stream.cpp
    mixer.cpp
    engine.cpp
    synth.cpp
    spectral.cpp
    sounds.cpp
    music.cpp)
target_include_directories(numen_audio PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(numen_audio PUBLIC numen_core nxformat nxcodec nxresample nxdevice nxutil)
target_compile_features(numen_audio PUBLIC cxx_std_20)
target_compile_options(numen_audio PRIVATE -Wall -Wextra -Wpedantic -O2)
target_compile_definitions(numen_audio PRIVATE NUMEN_NXMPEG_PLUGIN_FOLDER="${NXMPEG_PLUGIN_DIRECTORY}")
add_dependencies(numen_audio nxmpeg_plugins)

add_library(numen_audio_world STATIC world.cpp)
target_link_libraries(numen_audio_world PUBLIC numen_audio numen_scene numen_physics numen_effects)
target_compile_features(numen_audio_world PUBLIC cxx_std_20)
target_compile_options(numen_audio_world PRIVATE -Wall -Wextra -Wpedantic -O2)
