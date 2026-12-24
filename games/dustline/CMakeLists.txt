add_library(dustline_core STATIC course.cpp car.cpp sound.cpp dustline.cpp)
target_include_directories(dustline_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(dustline_core PUBLIC numen_games_kit numen_physics numen_audio numen_effects numen_render numen_procedural)
target_compile_features(dustline_core PUBLIC cxx_std_20)
target_compile_options(dustline_core PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(numen_dustline MACOSX_BUNDLE main.swift)
set_target_properties(numen_dustline PROPERTIES OUTPUT_NAME Dustline
    MACOSX_BUNDLE_BUNDLE_NAME "Dustline"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.games.dustline"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.games.dustline")
numen_app_icon(numen_dustline "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
target_link_libraries(numen_dustline PRIVATE NumenHost NumenEffects dustline_core)
target_compile_options(numen_dustline PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
numen_runnable(numen_dustline)
