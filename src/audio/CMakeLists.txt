if(NOT TARGET nxformat)
    set(NXMPEG_BUILD_NXPLAYER OFF CACHE BOOL "Build the nxplayer macOS app")
    set(BUILD_TESTING OFF)
    add_subdirectory("${PROJECT_SOURCE_DIR}/submodules/nxmpeg" "${PROJECT_BINARY_DIR}/submodules/nxmpeg")
endif()

add_library(nvmen_audio STATIC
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
target_include_directories(nvmen_audio PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(nvmen_audio PUBLIC nvmen_core nxformat nxcodec nxresample nxdevice nxutil)
target_compile_features(nvmen_audio PUBLIC cxx_std_20)
target_compile_options(nvmen_audio PRIVATE -Wall -Wextra -Wpedantic -O2)
target_compile_definitions(nvmen_audio PRIVATE NVMEN_NXMPEG_PLUGIN_FOLDER="${NXMPEG_PLUGIN_DIRECTORY}")
add_dependencies(nvmen_audio nxmpeg_plugins)

add_library(nvmen_audio_world STATIC world.cpp)
target_link_libraries(nvmen_audio_world PUBLIC nvmen_audio nvmen_scene nvmen_physics nvmen_effects)
target_compile_features(nvmen_audio_world PUBLIC cxx_std_20)
target_compile_options(nvmen_audio_world PRIVATE -Wall -Wextra -Wpedantic -O2)
