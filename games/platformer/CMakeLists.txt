add_executable(numen_platformer MACOSX_BUNDLE main.swift Basics.swift Fox.swift Creatures.swift Levels.swift Terrain.swift Backdrops.swift Props.swift Map.swift
    Game.swift Sound.swift Render.swift)
set_target_properties(numen_platformer PROPERTIES OUTPUT_NAME Platformer
    MACOSX_BUNDLE_BUNDLE_NAME "Platformer"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.games.platformer"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.games.platformer"
    XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
target_link_libraries(numen_platformer PRIVATE NumenSound NumenHost numen_audio numen_physics)
target_compile_options(numen_platformer PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/physics>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
numen_runnable(numen_platformer)
numen_app_icon(numen_platformer "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
