add_executable(nvmen_pharaoh MACOSX_BUNDLE main.swift)
set_target_properties(nvmen_pharaoh PROPERTIES OUTPUT_NAME Pharaoh
    MACOSX_BUNDLE_BUNDLE_NAME "Pharaoh"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.pharaoh"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.pharaoh")
target_link_libraries(nvmen_pharaoh PRIVATE NvmenSound NvmenHost NvmenLight)
nvmen_runnable(nvmen_pharaoh)
nvmen_app_icon(nvmen_pharaoh "${PROJECT_SOURCE_DIR}/doc/icon.svg")
