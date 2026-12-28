add_executable(nvmen_storm MACOSX_BUNDLE main.swift ../common/Viewer.swift)
set_target_properties(nvmen_storm PROPERTIES OUTPUT_NAME Storm
    MACOSX_BUNDLE_BUNDLE_NAME "Storm"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.storm"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.storm")
target_link_libraries(nvmen_storm PRIVATE NvmenSound NvmenHost NvmenEffects)
nvmen_runnable(nvmen_storm)
nvmen_app_icon(nvmen_storm "${PROJECT_SOURCE_DIR}/doc/icon.svg")
