add_library(jurassic_core STATIC beast.cpp stride.cpp flora.cpp valley.cpp voices.cpp music.cpp ../starfarer/arranger.cpp ../starfarer/ensemble.cpp ../starfarer/orchestra.cpp ../resonance/instruments.cpp)
target_include_directories(jurassic_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(jurassic_core PUBLIC nvmen_audio nvmen_render nvmen_procedural)
target_compile_features(jurassic_core PUBLIC cxx_std_20)
target_compile_options(jurassic_core PRIVATE -Wall -Wextra -Wpedantic -O3)

add_executable(nvmen_jurassic MACOSX_BUNDLE main.swift ../resonance/Output.swift ../common/Viewer.swift)
set_target_properties(nvmen_jurassic PROPERTIES OUTPUT_NAME Jurassic
    MACOSX_BUNDLE_BUNDLE_NAME "Jurassic"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.jurassic"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.jurassic")
target_link_libraries(nvmen_jurassic PRIVATE NvmenSound NvmenHost NvmenEffects jurassic_core)
target_compile_options(nvmen_jurassic PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/procedural>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_jurassic)
nvmen_app_icon(nvmen_jurassic "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
