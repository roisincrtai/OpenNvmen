add_executable(numen_ocean MACOSX_BUNDLE main.swift Ships.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(numen_ocean PROPERTIES OUTPUT_NAME Ocean
    MACOSX_BUNDLE_BUNDLE_NAME "Ocean"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.ocean"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.ocean")
target_link_libraries(numen_ocean PRIVATE NumenHost NumenSound)
numen_runnable(numen_ocean)
numen_app_icon(numen_ocean "${PROJECT_SOURCE_DIR}/doc/icon.svg")
