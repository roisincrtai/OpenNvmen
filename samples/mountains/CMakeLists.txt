add_executable(nvmen_mountains MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(nvmen_mountains PROPERTIES OUTPUT_NAME Mountains
    MACOSX_BUNDLE_BUNDLE_NAME "Mountains"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.mountains"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.mountains")
target_link_libraries(nvmen_mountains PRIVATE NvmenHost NvmenSound)
nvmen_runnable(nvmen_mountains)
nvmen_app_icon(nvmen_mountains "${PROJECT_SOURCE_DIR}/doc/icon.svg")
