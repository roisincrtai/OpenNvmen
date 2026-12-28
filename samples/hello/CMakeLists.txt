add_executable(nvmen_hello MACOSX_BUNDLE main.swift)
set_target_properties(nvmen_hello PROPERTIES OUTPUT_NAME Hello
    MACOSX_BUNDLE_BUNDLE_NAME "Hello"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.hello"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.hello")
target_link_libraries(nvmen_hello PRIVATE NvmenSound NvmenHost)
nvmen_runnable(nvmen_hello)
nvmen_app_icon(nvmen_hello "${PROJECT_SOURCE_DIR}/doc/icon.svg")
