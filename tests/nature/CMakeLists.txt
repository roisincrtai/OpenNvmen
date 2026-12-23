add_executable(numen_nature_tests nature_tests.cpp)
target_link_libraries(numen_nature_tests PRIVATE "-framework CoreFoundation" "-framework CoreGraphics" "-framework ImageIO")
target_compile_options(numen_nature_tests PRIVATE -Wall -Wextra -Wpedantic)
foreach(example volcano)
    foreach(graphics metal opengl)
        add_test(NAME numen.example.${example}.${graphics}
                 COMMAND numen_nature_tests $<TARGET_FILE:numen_${example}> $<TARGET_FILE:numen> ${graphics} ${example})
        set_tests_properties(numen.example.${example}.${graphics} PROPERTIES ENVIRONMENT NUMEN_AUDIO_SILENT=1 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME numen.example.${example}.match
             COMMAND numen_nature_tests --match $<TARGET_FILE:numen_${example}> $<TARGET_FILE:numen> ${example})
    set_tests_properties(numen.example.${example}.match PROPERTIES ENVIRONMENT NUMEN_AUDIO_SILENT=1 RUN_SERIAL TRUE)
endforeach()
