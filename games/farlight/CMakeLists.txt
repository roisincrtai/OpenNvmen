add_library(farlight_core STATIC ships.cpp sound.cpp farlight.cpp)
target_include_directories(farlight_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(farlight_core PUBLIC numen_games_kit numen_navigation numen_physics numen_audio numen_render numen_procedural)
target_compile_features(farlight_core PUBLIC cxx_std_20)
target_compile_options(farlight_core PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(numen_farlight MACOSX_BUNDLE main.swift)
set_target_properties(numen_farlight PROPERTIES OUTPUT_NAME Farlight
    MACOSX_BUNDLE_BUNDLE_NAME "Farlight"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.games.farlight"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.games.farlight")
numen_app_icon(numen_farlight "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
target_link_libraries(numen_farlight PRIVATE NumenHost NumenEffects farlight_core)
target_compile_options(numen_farlight PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
numen_runnable(numen_farlight)
