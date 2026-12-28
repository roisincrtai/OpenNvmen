add_executable(nvmen_ocean MACOSX_BUNDLE main.swift Ships.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(nvmen_ocean PROPERTIES OUTPUT_NAME Ocean
    MACOSX_BUNDLE_BUNDLE_NAME "Ocean"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.ocean"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.ocean")
target_link_libraries(nvmen_ocean PRIVATE NvmenHost NvmenSound)
nvmen_runnable(nvmen_ocean)
nvmen_app_icon(nvmen_ocean "${PROJECT_SOURCE_DIR}/doc/icon.svg")
