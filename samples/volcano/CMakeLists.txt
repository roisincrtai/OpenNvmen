add_executable(nvmen_volcano MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(nvmen_volcano PROPERTIES OUTPUT_NAME Volcano
    MACOSX_BUNDLE_BUNDLE_NAME "Volcano"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.volcano"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.volcano")
target_link_libraries(nvmen_volcano PRIVATE NvmenSound NvmenHost NvmenEffects)
nvmen_runnable(nvmen_volcano)
nvmen_app_icon(nvmen_volcano "${PROJECT_SOURCE_DIR}/doc/icon.svg")
