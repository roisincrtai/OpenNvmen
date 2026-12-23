add_library(NumenHost STATIC Host.swift Picture.swift Scene.swift Graphics.swift Shading.swift MetalGraphics.swift OpenGLGraphics.swift PNGFile.swift)
set_target_properties(NumenHost PROPERTIES XCODE_ATTRIBUTE_SWIFT_VERSION "5.0" XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
target_link_libraries(NumenHost PUBLIC numen_control numen_render)
target_compile_options(NumenHost PUBLIC
    "$<$<COMPILE_LANGUAGE:Swift>:-cxx-interoperability-mode=default>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -std=c++20>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -DGL_SILENCE_DEPRECATION>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/control>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/render>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/procedural>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/core>")
target_include_directories(NumenHost INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
