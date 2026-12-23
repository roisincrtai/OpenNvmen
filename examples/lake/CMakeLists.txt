add_executable(numen_lake MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(numen_lake PROPERTIES OUTPUT_NAME Lake
    MACOSX_BUNDLE_BUNDLE_NAME "Lake"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.lake"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.lake")
target_link_libraries(numen_lake PRIVATE NumenHost NumenSound)
numen_runnable(numen_lake)
numen_app_icon(numen_lake "${PROJECT_SOURCE_DIR}/doc/icon.svg")
