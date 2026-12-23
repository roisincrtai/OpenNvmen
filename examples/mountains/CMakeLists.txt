add_executable(numen_mountains MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(numen_mountains PROPERTIES OUTPUT_NAME Mountains
    MACOSX_BUNDLE_BUNDLE_NAME "Mountains"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.mountains"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.mountains")
target_link_libraries(numen_mountains PRIVATE NumenHost NumenSound)
numen_runnable(numen_mountains)
numen_app_icon(numen_mountains "${PROJECT_SOURCE_DIR}/doc/icon.svg")
