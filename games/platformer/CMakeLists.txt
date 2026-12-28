add_library(platformer_pixels STATIC pixels.cpp)
target_include_directories(platformer_pixels PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(platformer_pixels PUBLIC nvmen_render nvmen_procedural)
target_compile_features(platformer_pixels PUBLIC cxx_std_20)
target_compile_options(platformer_pixels PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(nvmen_platformer MACOSX_BUNDLE main.swift Basics.swift Fox.swift Creatures.swift Levels.swift Terrain.swift Backdrops.swift Props.swift Map.swift
    Game.swift Sound.swift Render.swift Texture.swift Lighting.swift Typeface.swift Foliage.swift Library.swift)
set_target_properties(nvmen_platformer PROPERTIES OUTPUT_NAME Platformer
    MACOSX_BUNDLE_BUNDLE_NAME "Platformer"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennvmen.games.platformer"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennvmen.games.platformer"
    XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
target_link_libraries(nvmen_platformer PRIVATE NvmenSound NvmenHost nvmen_audio nvmen_physics platformer_pixels)
target_compile_options(nvmen_platformer PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/physics>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/procedural>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
nvmen_runnable(nvmen_platformer)
nvmen_app_icon(nvmen_platformer "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
