add_library(tidewick_core STATIC paint.cpp tiles.cpp props.cpp actors.cpp scenery.cpp sound.cpp levels.cpp world.cpp draw.cpp game.cpp)
target_include_directories(tidewick_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tidewick_core PUBLIC nvmen_physics nvmen_audio nvmen_render nvmen_procedural)
target_compile_features(tidewick_core PUBLIC cxx_std_20)
target_compile_options(tidewick_core PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(nvmen_tidewick MACOSX_BUNDLE main.swift)
set_target_properties(nvmen_tidewick PROPERTIES OUTPUT_NAME Tidewick
    MACOSX_BUNDLE_BUNDLE_NAME "Tidewick"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.games.tidewick"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.games.tidewick"
    XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
target_link_libraries(nvmen_tidewick PRIVATE NvmenSound NvmenHost tidewick_core)
target_compile_options(nvmen_tidewick PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/procedural>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_tidewick)
nvmen_app_icon(nvmen_tidewick "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
