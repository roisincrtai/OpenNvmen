add_library(resonance_core STATIC instruments.cpp piece.cpp show.cpp hall.cpp)
target_include_directories(resonance_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(resonance_core PUBLIC numen_audio numen_render)
target_compile_features(resonance_core PUBLIC cxx_std_20)
target_compile_options(resonance_core PRIVATE -Wall -Wextra -Wpedantic -O3)

add_executable(numen_resonance MACOSX_BUNDLE main.swift Hall.swift Flight.swift Sea.swift Output.swift "${PROJECT_SOURCE_DIR}/doc/logo.svg")
set_source_files_properties("${PROJECT_SOURCE_DIR}/doc/logo.svg" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
set_target_properties(numen_resonance PROPERTIES OUTPUT_NAME Resonance
    MACOSX_BUNDLE_BUNDLE_NAME "Resonance"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.samples.resonance"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.samples.resonance")
target_link_libraries(numen_resonance PRIVATE NumenHost NumenEffects resonance_core "-framework CoreAudio")
target_compile_options(numen_resonance PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/effects>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
numen_runnable(numen_resonance)
numen_app_icon(numen_resonance "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
