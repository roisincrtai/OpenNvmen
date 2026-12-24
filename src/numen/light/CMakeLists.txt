set(NUMEN_LIGHT_SHADERS layout.shade common.shade trace.shade path.shade denoise.shade tracing.shade prelude.metal hook.metal kernels.metal
    tracekernels.metal prelude.glsl hook.glsl passes.glsl tracepasses.glsl)
set(NUMEN_LIGHT_TEXT "#include <cstddef>\nnamespace numen::light::text {\n")
foreach(shader ${NUMEN_LIGHT_SHADERS})
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}" NUMEN_LIGHT_SHADER)
    string(MAKE_C_IDENTIFIER "${shader}" NUMEN_LIGHT_NAME)
    string(APPEND NUMEN_LIGHT_TEXT "extern const char *const ${NUMEN_LIGHT_NAME};\nconst char *const ${NUMEN_LIGHT_NAME} = R\"numen(${NUMEN_LIGHT_SHADER})numen\";\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}")
endforeach()
string(APPEND NUMEN_LIGHT_TEXT "}\n")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shader_text.cpp" CONTENT "${NUMEN_LIGHT_TEXT}" @ONLY)

add_library(numen_light STATIC workers.cpp bvh.cpp world.cpp processor.cpp scenes.cpp pharaoh.cpp sources.cpp bridge.cpp mirror.cpp "${CMAKE_CURRENT_BINARY_DIR}/shader_text.cpp")
target_include_directories(numen_light PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(numen_light PUBLIC numen_core numen_render)
target_compile_features(numen_light PUBLIC cxx_std_20)
target_compile_options(numen_light PRIVATE -Wall -Wextra -Wpedantic "$<$<NOT:$<CONFIG:Debug>>:-O2>")

if(APPLE)
    add_library(NumenLight STATIC metal/MetalLight.swift opengl/OpenGLLight.swift LightShow.swift)
    set_target_properties(NumenLight PROPERTIES Swift_MODULE_NAME NumenLight XCODE_ATTRIBUTE_SWIFT_VERSION "5.0" XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
    set_target_properties(NumenLight PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
        string(TOUPPER "${config}" config_upper)
        set_target_properties(NumenLight PROPERTIES ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_CURRENT_BINARY_DIR}/${config}")
    endforeach()
    target_link_libraries(NumenLight PUBLIC numen_light "-framework Metal" "-framework OpenGL")
    target_compile_options(NumenLight PUBLIC
        "$<$<COMPILE_LANGUAGE:Swift>:-cxx-interoperability-mode=default>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -std=c++20>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -DGL_SILENCE_DEPRECATION>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen/core>")
    target_compile_options(NumenLight PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:-O>")
    target_include_directories(NumenLight INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
endif()
