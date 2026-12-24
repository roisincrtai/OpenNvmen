add_library(platformer_pixels STATIC pixels.cpp)
target_include_directories(platformer_pixels PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(platformer_pixels PUBLIC numen_render numen_procedural)
target_compile_features(platformer_pixels PUBLIC cxx_std_20)
target_compile_options(platformer_pixels PRIVATE -Wall -Wextra -Wpedantic -O2)

add_executable(numen_platformer MACOSX_BUNDLE main.swift Basics.swift Fox.swift Creatures.swift Levels.swift Terrain.swift Backdrops.swift Props.swift Map.swift
    Game.swift Sound.swift Render.swift Texture.swift Lighting.swift Typeface.swift Foliage.swift Library.swift)
set_target_properties(numen_platformer PROPERTIES OUTPUT_NAME Platformer
    MACOSX_BUNDLE_BUNDLE_NAME "Platformer"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennumen.games.platformer"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.opennumen.games.platformer"
    XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
target_link_libraries(numen_platformer PRIVATE NumenSound NumenHost numen_audio numen_physics platformer_pixels)
target_compile_options(numen_platformer PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/physics>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/procedural>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
numen_runnable(numen_platformer)
numen_app_icon(numen_platformer "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg")
