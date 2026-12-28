add_executable(nvmen_alien_star MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(nvmen_alien_star PROPERTIES OUTPUT_NAME AlienStar
    MACOSX_BUNDLE_BUNDLE_NAME "Alien Star"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.alien-star"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.alien-star")
target_link_libraries(nvmen_alien_star PRIVATE NvmenSound NvmenHost)
nvmen_runnable(nvmen_alien_star)
nvmen_app_icon(nvmen_alien_star "${PROJECT_SOURCE_DIR}/doc/icon.svg")
