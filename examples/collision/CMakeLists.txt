add_executable(numen_collision MACOSX_BUNDLE main.swift)
set_target_properties(numen_collision PROPERTIES OUTPUT_NAME Collision
    MACOSX_BUNDLE_BUNDLE_NAME "Collision"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.collision"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.collision")
target_link_libraries(numen_collision PRIVATE NumenHost NumenEffects)
numen_runnable(numen_collision)
numen_app_icon(numen_collision "${PROJECT_SOURCE_DIR}/doc/icon.svg")
