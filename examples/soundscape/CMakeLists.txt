add_executable(numen_soundscape main.swift)
set_target_properties(numen_soundscape PROPERTIES OUTPUT_NAME soundscape)
target_link_libraries(numen_soundscape PRIVATE NumenHost numen_audio)
target_compile_options(numen_soundscape PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:-O>")
