add_executable(nvmen_collision MACOSX_BUNDLE main.swift Galaxies.swift GalaxyShading.swift)
set_target_properties(nvmen_collision PROPERTIES OUTPUT_NAME Collision
    MACOSX_BUNDLE_BUNDLE_NAME "Collision"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.collision"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.collision")
target_link_libraries(nvmen_collision PRIVATE NvmenHost NvmenEffects nvmen_audio)
target_compile_options(nvmen_collision PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_collision)
nvmen_app_icon(nvmen_collision "${PROJECT_SOURCE_DIR}/doc/icon.svg")
