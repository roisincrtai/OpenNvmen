add_executable(nvmen_machine_world MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(nvmen_machine_world PROPERTIES OUTPUT_NAME MachineWorld
    MACOSX_BUNDLE_BUNDLE_NAME "Machine World"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.machine-world"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.machine-world")
target_link_libraries(nvmen_machine_world PRIVATE NvmenSound NvmenHost)
nvmen_runnable(nvmen_machine_world)
nvmen_app_icon(nvmen_machine_world "${PROJECT_SOURCE_DIR}/doc/icon.svg")
