add_executable(nvmen_battle_station MACOSX_BUNDLE main.swift ../common/Viewer.swift ../common/Cue.swift)
set_target_properties(nvmen_battle_station PROPERTIES OUTPUT_NAME BattleStation
    MACOSX_BUNDLE_BUNDLE_NAME "Battle Station"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.samples.battle-station"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.samples.battle-station")
target_link_libraries(nvmen_battle_station PRIVATE NvmenSound NvmenHost nvmen_navigation)
target_compile_options(nvmen_battle_station PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/navigation>")
nvmen_runnable(nvmen_battle_station)
nvmen_app_icon(nvmen_battle_station "${PROJECT_SOURCE_DIR}/doc/icon.svg")
