add_executable(numen_particles MACOSX_BUNDLE main.swift ../common/Viewer.swift)
set_target_properties(numen_particles PROPERTIES OUTPUT_NAME Particles
    MACOSX_BUNDLE_BUNDLE_NAME "Particles"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.particles"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.particles")
target_link_libraries(numen_particles PRIVATE NumenSound NumenHost NumenEffects)
numen_runnable(numen_particles)
numen_app_icon(numen_particles "${PROJECT_SOURCE_DIR}/doc/icon.svg")
