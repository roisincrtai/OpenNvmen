add_executable(numen_alien_star MACOSX_BUNDLE main.swift)
set_target_properties(numen_alien_star PROPERTIES
    OUTPUT_NAME AlienStar
    MACOSX_BUNDLE_BUNDLE_NAME "Alien Star"
    MACOSX_BUNDLE_GUI_IDENTIFIER org.opennumen.examples.alien-star
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER org.opennumen.examples.alien-star
    XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
target_link_libraries(numen_alien_star PRIVATE NumenHost)
