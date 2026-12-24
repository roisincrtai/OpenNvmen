add_library(NumenSound STATIC Soundtrack.swift SoundSpace.swift)
set_target_properties(NumenSound PROPERTIES XCODE_ATTRIBUTE_SWIFT_VERSION "5.0" XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
set_target_properties(NumenSound PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${config}" config_upper)
    set_target_properties(NumenSound PROPERTIES ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_CURRENT_BINARY_DIR}/${config}")
endforeach()
target_link_libraries(NumenSound PUBLIC NumenHost numen_audio)
target_compile_options(NumenSound PUBLIC
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/numen/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src/numen>")
target_compile_options(NumenSound PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:-O>")
target_include_directories(NumenSound INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
