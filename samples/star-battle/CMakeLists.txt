add_executable(nvmen_star_battle MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(nvmen_star_battle PROPERTIES OUTPUT_NAME StarBattle
    MACOSX_BUNDLE_BUNDLE_NAME "Star Battle"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.star-battle"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.star-battle")
target_link_libraries(nvmen_star_battle PRIVATE NvmenSound NvmenHost nvmen_navigation nvmen_physics)
target_compile_options(nvmen_star_battle PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/navigation>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/physics>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src>")
nvmen_runnable(nvmen_star_battle)
nvmen_app_icon(nvmen_star_battle "${PROJECT_SOURCE_DIR}/doc/icon.svg")
