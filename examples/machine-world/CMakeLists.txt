add_executable(numen_machine_world MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(numen_machine_world PROPERTIES OUTPUT_NAME MachineWorld
    MACOSX_BUNDLE_BUNDLE_NAME "Machine World"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.machine-world"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.machine-world")
target_link_libraries(numen_machine_world PRIVATE NumenSound NumenHost)
numen_runnable(numen_machine_world)
numen_app_icon(numen_machine_world "${PROJECT_SOURCE_DIR}/doc/icon.svg")
