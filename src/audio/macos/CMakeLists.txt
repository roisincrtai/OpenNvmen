add_library(NvmenSound STATIC Soundtrack.swift SoundSpace.swift)
set_target_properties(NvmenSound PROPERTIES XCODE_ATTRIBUTE_SWIFT_VERSION "5.0" XCODE_ATTRIBUTE_LM_SKIP_METADATA_EXTRACTION YES)
set_target_properties(NvmenSound PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${config}" config_upper)
    set_target_properties(NvmenSound PROPERTIES ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_CURRENT_BINARY_DIR}/${config}")
endforeach()
target_link_libraries(NvmenSound PUBLIC NvmenHost nvmen_audio)
target_compile_options(NvmenSound PUBLIC
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-I ${PROJECT_SOURCE_DIR}/src/audio>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -I${PROJECT_SOURCE_DIR}/src>")
target_compile_options(NvmenSound PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:-O>")
target_include_directories(NvmenSound INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
