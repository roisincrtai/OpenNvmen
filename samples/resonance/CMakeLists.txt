add_library(resonance_core STATIC instruments.cpp piece.cpp show.cpp hall.cpp)
target_include_directories(resonance_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(resonance_core PUBLIC nvmen_audio nvmen_render)
target_compile_features(resonance_core PUBLIC cxx_std_20)
target_compile_options(resonance_core PRIVATE -Wall -Wextra -Wpedantic -O3)

add_executable(nvmen_resonance MACOSX_BUNDLE main.swift Hall.swift Flight.swift Sea.swift Output.swift "${PROJECT_SOURCE_DIR}/logos/01.svg")
set_source_files_properties("${PROJECT_SOURCE_DIR}/logos/01.svg" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
set_target_properties(nvmen_resonance PROPERTIES OUTPUT_NAME Resonance
    MACOSX_BUNDLE_BUNDLE_NAME "Resonance"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.resonance"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.resonance")
target_link_libraries(nvmen_resonance PRIVATE NvmenHost NvmenEffects resonance_core "-framework CoreAudio")
target_compile_options(nvmen_resonance PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_resonance)
nvmen_app_icon(nvmen_resonance "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
