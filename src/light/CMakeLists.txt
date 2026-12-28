set(NVMEN_LIGHT_SHADERS layout.shade common.shade trace.shade path.shade denoise.shade tracing.shade prelude.metal hook.metal kernels.metal
    tracekernels.metal prelude.glsl hook.glsl passes.glsl tracepasses.glsl)
set(NVMEN_LIGHT_TEXT "#include <cstddef>\nnamespace nvmen::light::text {\n")
foreach(shader ${NVMEN_LIGHT_SHADERS})
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}" NVMEN_LIGHT_SHADER)
    string(MAKE_C_IDENTIFIER "${shader}" NVMEN_LIGHT_NAME)
    string(APPEND NVMEN_LIGHT_TEXT "extern const char *const ${NVMEN_LIGHT_NAME};\nconst char *const ${NVMEN_LIGHT_NAME} = R\"nvmen(${NVMEN_LIGHT_SHADER})nvmen\";\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}")
endforeach()
string(APPEND NVMEN_LIGHT_TEXT "}\n")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shader_text.cpp" CONTENT "${NVMEN_LIGHT_TEXT}" @ONLY)

add_library(nvmen_light STATIC workers.cpp bvh.cpp world.cpp processor.cpp scenes.cpp pharaoh.cpp sources.cpp bridge.cpp mirror.cpp "${CMAKE_CURRENT_BINARY_DIR}/shader_text.cpp")
target_include_directories(nvmen_light PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(nvmen_light PUBLIC nvmen_core nvmen_render)
target_compile_features(nvmen_light PUBLIC cxx_std_20)
target_compile_options(nvmen_light PRIVATE -Wall -Wextra -Wpedantic "$<$<NOT:$<CONFIG:Debug>>:-O2>")

if(APPLE)
    add_library(NvmenLight STATIC metal/MetalLight.swift opengl/OpenGLLight.swift LightShow.swift)
    set_target_properties(NvmenLight PROPERTIES Swift_MODULE_NAME NvmenLight XCODE_ATTRIBUTE_SWIFT_VERSION "5.0" XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
    set_target_properties(NvmenLight PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
        string(TOUPPER "${config}" config_upper)
        set_target_properties(NvmenLight PROPERTIES ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_CURRENT_BINARY_DIR}/${config}")
    endforeach()
    target_link_libraries(NvmenLight PUBLIC nvmen_light "-framework Metal" "-framework OpenGL")
    target_compile_options(NvmenLight PUBLIC
        "$<$<COMPILE_LANGUAGE:Swift>:-cxx-interoperability-mode=default>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -std=c++20>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -DGL_SILENCE_DEPRECATION>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${CMAKE_CURRENT_SOURCE_DIR}>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src>"
        "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/core>")
    target_compile_options(NvmenLight PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:-O>")
    target_include_directories(NvmenLight INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
endif()
