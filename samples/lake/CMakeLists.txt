add_executable(nvmen_lake MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(nvmen_lake PROPERTIES OUTPUT_NAME Lake
    MACOSX_BUNDLE_BUNDLE_NAME "Lake"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.lake"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.lake")
target_link_libraries(nvmen_lake PRIVATE NvmenHost NvmenSound)
nvmen_runnable(nvmen_lake)
nvmen_app_icon(nvmen_lake "${PROJECT_SOURCE_DIR}/doc/icon.svg")
