add_executable(numen_hello MACOSX_BUNDLE main.swift)
set_target_properties(numen_hello PROPERTIES OUTPUT_NAME Hello
    MACOSX_BUNDLE_BUNDLE_NAME "Hello"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.hello"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.hello")
target_link_libraries(numen_hello PRIVATE NumenSound NumenHost)
numen_runnable(numen_hello)
numen_app_icon(numen_hello "${PROJECT_SOURCE_DIR}/doc/icon.svg")
