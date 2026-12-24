add_library(NumenHost STATIC Host.swift Picture.swift Scene.swift Graphics.swift Shading.swift SpaceShading.swift SpacePasses.swift MetalGraphics.swift OpenGLGraphics.swift PNGFile.swift Canvas.swift CanvasGraphics.swift Input.swift Mouse.swift Drawing.swift FeatureHost.swift FeatureMetal.swift FeatureOpenGL.swift LightShading.swift Lighting.swift Textures.swift MetalLighting.swift OpenGLLighting.swift PassClock.swift Tracing.swift Instances.swift Recorder.swift)
set_target_properties(NumenHost PROPERTIES XCODE_ATTRIBUTE_SWIFT_VERSION "5.0" XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
set_target_properties(NumenHost PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${config}" config_upper)
    set_target_properties(NumenHost PROPERTIES ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_CURRENT_BINARY_DIR}/${config}")
endforeach()
target_link_libraries(NumenHost PUBLIC numen_control numen_render NumenLight "-framework GameController" "-framework AVFoundation" "-framework MetalPerformanceShaders")
target_compile_options(NumenHost PUBLIC
    "$<$<COMPILE_LANGUAGE:Swift>:-cxx-interoperability-mode=default>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -std=c++20>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -DGL_SILENCE_DEPRECATION>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/control>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/procedural>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>")
target_include_directories(NumenHost INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
