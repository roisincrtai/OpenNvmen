add_library(starfarer_core STATIC craft.cpp score.cpp longlight.cpp arranger.cpp ensemble.cpp orchestra.cpp motion.cpp ../resonance/instruments.cpp)
target_include_directories(starfarer_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(starfarer_core PUBLIC nvmen_audio nvmen_render nvmen_effects)
target_compile_features(starfarer_core PUBLIC cxx_std_20)
target_compile_options(starfarer_core PRIVATE -Wall -Wextra -Wpedantic -O3)

add_executable(nvmen_starfarer MACOSX_BUNDLE main.swift Voyage.swift Places.swift Film.swift Journal.swift ../resonance/Output.swift ../common/Viewer.swift)
set_target_properties(nvmen_starfarer PROPERTIES OUTPUT_NAME Starfarer
    MACOSX_BUNDLE_BUNDLE_NAME "Starfarer"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.starfarer"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.starfarer")
target_link_libraries(nvmen_starfarer PRIVATE NvmenSound NvmenHost NvmenEffects nvmen_navigation starfarer_core)
target_compile_options(nvmen_starfarer PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/navigation>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_starfarer)
nvmen_app_icon(nvmen_starfarer "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
