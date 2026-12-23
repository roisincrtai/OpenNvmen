add_executable(numen_battle_station MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(numen_battle_station PROPERTIES OUTPUT_NAME BattleStation
    MACOSX_BUNDLE_BUNDLE_NAME "Battle Station"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.examples.battle-station"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.examples.battle-station")
target_link_libraries(numen_battle_station PRIVATE NumenSound NumenHost numen_navigation)
target_compile_options(numen_battle_station PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/navigation>")
numen_runnable(numen_battle_station)
numen_app_icon(numen_battle_station "${PROJECT_SOURCE_DIR}/doc/icon.svg")
