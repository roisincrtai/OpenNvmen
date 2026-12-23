add_executable(numen_soundscape MACOSX_BUNDLE main.swift)
set_target_properties(numen_soundscape PROPERTIES OUTPUT_NAME Soundscape
    MACOSX_BUNDLE_BUNDLE_NAME "Soundscape"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.soundscape"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.soundscape")
target_link_libraries(numen_soundscape PRIVATE NumenHost numen_audio)
target_compile_options(numen_soundscape PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
numen_runnable(numen_soundscape)
numen_app_icon(numen_soundscape "${PROJECT_SOURCE_DIR}/doc/icon.svg")
