add_library(saltmere_core STATIC island.cpp hiker.cpp sound.cpp saltmere.cpp)
target_include_directories(saltmere_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(saltmere_core PUBLIC numen_games_kit numen_physics numen_animation numen_audio numen_effects numen_render numen_procedural)
target_compile_features(saltmere_core PUBLIC cxx_std_20)
target_compile_options(saltmere_core PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(numen_saltmere MACOSX_BUNDLE main.swift)
set_target_properties(numen_saltmere PROPERTIES OUTPUT_NAME Saltmere
    MACOSX_BUNDLE_BUNDLE_NAME "Saltmere"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.games.saltmere"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.games.saltmere")
numen_app_icon(numen_saltmere "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
target_link_libraries(numen_saltmere PRIVATE NumenHost NumenEffects saltmere_core)
target_compile_options(numen_saltmere PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
numen_runnable(numen_saltmere)
