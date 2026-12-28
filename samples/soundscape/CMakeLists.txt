add_executable(nvmen_soundscape MACOSX_BUNDLE main.swift)
set_target_properties(nvmen_soundscape PROPERTIES OUTPUT_NAME Soundscape
    MACOSX_BUNDLE_BUNDLE_NAME "Soundscape"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.soundscape"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.soundscape")
target_link_libraries(nvmen_soundscape PRIVATE NvmenHost nvmen_audio)
target_compile_options(nvmen_soundscape PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_soundscape)
nvmen_app_icon(nvmen_soundscape "${PROJECT_SOURCE_DIR}/doc/icon.svg")
