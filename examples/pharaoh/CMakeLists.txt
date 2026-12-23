add_executable(numen_pharaoh MACOSX_BUNDLE main.swift)
set_target_properties(numen_pharaoh PROPERTIES OUTPUT_NAME Pharaoh
    MACOSX_BUNDLE_BUNDLE_NAME "Pharaoh"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.pharaoh"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.pharaoh")
target_link_libraries(numen_pharaoh PRIVATE NumenSound NumenHost NumenLight)
numen_runnable(numen_pharaoh)
numen_app_icon(numen_pharaoh "${PROJECT_SOURCE_DIR}/doc/icon.svg")
