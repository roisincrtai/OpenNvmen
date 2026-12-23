add_executable(numen_star_battle MACOSX_BUNDLE main.swift)
set_target_properties(numen_star_battle PROPERTIES
    OUTPUT_NAME StarBattle
    MACOSX_BUNDLE_BUNDLE_NAME "Star Battle"
    MACOSX_BUNDLE_GUI_IDENTIFIER org.opennumen.examples.star-battle
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER org.opennumen.examples.star-battle
    XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
target_link_libraries(numen_star_battle PRIVATE NumenHost numen_navigation numen_physics)
target_compile_options(numen_star_battle PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/navigation>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/physics>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen>")
