add_library(dustline_core STATIC course.cpp car.cpp motor.cpp sound.cpp dustline.cpp)
target_include_directories(dustline_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(dustline_core PUBLIC nvmen_games_kit nvmen_physics nvmen_audio nvmen_effects nvmen_render nvmen_procedural)
target_compile_features(dustline_core PUBLIC cxx_std_20)
target_compile_options(dustline_core PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(nvmen_dustline MACOSX_BUNDLE main.swift)
set_target_properties(nvmen_dustline PROPERTIES OUTPUT_NAME Dustline
    MACOSX_BUNDLE_BUNDLE_NAME "Dustline"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.games.dustline"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.games.dustline")
nvmen_app_icon(nvmen_dustline "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
target_link_libraries(nvmen_dustline PRIVATE NvmenHost NvmenEffects dustline_core)
target_compile_options(nvmen_dustline PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_dustline)
