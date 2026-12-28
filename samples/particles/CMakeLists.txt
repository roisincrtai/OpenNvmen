add_executable(nvmen_particles MACOSX_BUNDLE main.swift ../common/Viewer.swift)
set_target_properties(nvmen_particles PROPERTIES OUTPUT_NAME Particles
    MACOSX_BUNDLE_BUNDLE_NAME "Particles"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.particles"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.particles")
target_link_libraries(nvmen_particles PRIVATE NvmenSound NvmenHost NvmenEffects)
nvmen_runnable(nvmen_particles)
nvmen_app_icon(nvmen_particles "${PROJECT_SOURCE_DIR}/doc/icon.svg")
