add_executable(numen_alien_star MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(numen_alien_star PROPERTIES OUTPUT_NAME AlienStar
    MACOSX_BUNDLE_BUNDLE_NAME "Alien Star"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.alien-star"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.alien-star")
target_link_libraries(numen_alien_star PRIVATE NumenSound NumenHost)
numen_runnable(numen_alien_star)
numen_app_icon(numen_alien_star "${PROJECT_SOURCE_DIR}/doc/icon.svg")
