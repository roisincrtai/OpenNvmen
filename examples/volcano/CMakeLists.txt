add_executable(numen_volcano MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(numen_volcano PROPERTIES OUTPUT_NAME Volcano
    MACOSX_BUNDLE_BUNDLE_NAME "Volcano"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.volcano"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.volcano")
target_link_libraries(numen_volcano PRIVATE NumenSound NumenHost NumenEffects)
numen_runnable(numen_volcano)
numen_app_icon(numen_volcano "${PROJECT_SOURCE_DIR}/doc/icon.svg")
