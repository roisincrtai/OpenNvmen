add_library(NumenHost STATIC Host.swift Picture.swift Graphics.swift MetalGraphics.swift OpenGLGraphics.swift PNGFile.swift)
set_target_properties(NumenHost PROPERTIES Swift_MODULE_NAME NumenHost)
target_link_libraries(NumenHost PUBLIC numen_control)
target_compile_options(NumenHost PUBLIC
    "$<$<COMPILE_LANGUAGE:Swift>:-cxx-interoperability-mode=default>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -std=c++20>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -DGL_SILENCE_DEPRECATION>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/control>")
target_include_directories(NumenHost INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
