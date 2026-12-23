add_executable(numen_palace MACOSX_BUNDLE main.swift)
set_target_properties(numen_palace PROPERTIES OUTPUT_NAME Palace
    MACOSX_BUNDLE_BUNDLE_NAME "Palace"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.palace"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.palace")
target_link_libraries(numen_palace PRIVATE NumenSound NumenHost NumenLight)
numen_runnable(numen_palace)
numen_app_icon(numen_palace "${PROJECT_SOURCE_DIR}/doc/icon.svg")
