add_executable(numen_storm MACOSX_BUNDLE main.swift ../common/Viewer.swift)
set_target_properties(numen_storm PROPERTIES OUTPUT_NAME Storm
    MACOSX_BUNDLE_BUNDLE_NAME "Storm"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.storm"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.storm")
target_link_libraries(numen_storm PRIVATE NumenSound NumenHost NumenEffects)
numen_runnable(numen_storm)
numen_app_icon(numen_storm "${PROJECT_SOURCE_DIR}/doc/icon.svg")
