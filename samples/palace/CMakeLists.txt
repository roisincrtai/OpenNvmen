add_executable(nvmen_palace MACOSX_BUNDLE main.swift)
set_target_properties(nvmen_palace PROPERTIES OUTPUT_NAME Palace
    MACOSX_BUNDLE_BUNDLE_NAME "Palace"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.palace"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.palace")
target_link_libraries(nvmen_palace PRIVATE NvmenSound NvmenHost NvmenLight)
nvmen_runnable(nvmen_palace)
nvmen_app_icon(nvmen_palace "${PROJECT_SOURCE_DIR}/doc/icon.svg")
