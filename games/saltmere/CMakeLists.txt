add_library(saltmere_core STATIC island.cpp hiker.cpp sound.cpp saltmere.cpp)
target_include_directories(saltmere_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(saltmere_core PUBLIC nvmen_games_kit nvmen_physics nvmen_animation nvmen_audio nvmen_effects nvmen_render nvmen_procedural)
target_compile_features(saltmere_core PUBLIC cxx_std_20)
target_compile_options(saltmere_core PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(nvmen_saltmere MACOSX_BUNDLE main.swift)
set_target_properties(nvmen_saltmere PROPERTIES OUTPUT_NAME Saltmere
    MACOSX_BUNDLE_BUNDLE_NAME "Saltmere"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.games.saltmere"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.games.saltmere")
nvmen_app_icon(nvmen_saltmere "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
target_link_libraries(nvmen_saltmere PRIVATE NvmenHost NvmenEffects saltmere_core)
target_compile_options(nvmen_saltmere PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_saltmere)
