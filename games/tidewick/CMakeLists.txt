add_library(tidewick_core STATIC paint.cpp tiles.cpp props.cpp actors.cpp scenery.cpp sound.cpp levels.cpp world.cpp draw.cpp game.cpp)
target_include_directories(tidewick_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tidewick_core PUBLIC numen_physics numen_audio numen_render numen_procedural)
target_compile_features(tidewick_core PUBLIC cxx_std_20)
target_compile_options(tidewick_core PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(numen_tidewick MACOSX_BUNDLE main.swift)
set_target_properties(numen_tidewick PROPERTIES OUTPUT_NAME Tidewick
    MACOSX_BUNDLE_BUNDLE_NAME "Tidewick"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.games.tidewick"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.games.tidewick"
    XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
target_link_libraries(numen_tidewick PRIVATE NumenSound NumenHost tidewick_core)
target_compile_options(numen_tidewick PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/procedural>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
numen_runnable(numen_tidewick)
numen_app_icon(numen_tidewick "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
