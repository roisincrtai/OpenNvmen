add_library(farlight_core STATIC ships.cpp sound.cpp farlight.cpp)
target_include_directories(farlight_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(farlight_core PUBLIC nvmen_games_kit nvmen_navigation nvmen_physics nvmen_audio nvmen_render nvmen_procedural)
target_compile_features(farlight_core PUBLIC cxx_std_20)
target_compile_options(farlight_core PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(nvmen_farlight MACOSX_BUNDLE main.swift Fire.swift)
set_target_properties(nvmen_farlight PROPERTIES OUTPUT_NAME Farlight
    MACOSX_BUNDLE_BUNDLE_NAME "Farlight"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.games.farlight"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.games.farlight")
nvmen_app_icon(nvmen_farlight "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
target_link_libraries(nvmen_farlight PRIVATE NvmenHost NvmenEffects farlight_core)
target_compile_options(nvmen_farlight PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_farlight)
