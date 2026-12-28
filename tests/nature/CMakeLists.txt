add_executable(nvmen_nature_tests nature_tests.cpp)
target_link_libraries(nvmen_nature_tests PRIVATE "-framework CoreFoundation" "-framework CoreGraphics" "-framework ImageIO")
target_compile_options(nvmen_nature_tests PRIVATE -Wall -Wextra -Wpedantic)
foreach(example volcano)
    foreach(graphics metal opengl)
        add_test(NAME nvmen.sample.${example}.${graphics}
                 COMMAND nvmen_nature_tests $<TARGET_FILE:nvmen_${example}> $<TARGET_FILE:nvmen> ${graphics} ${example})
        set_tests_properties(nvmen.sample.${example}.${graphics} PROPERTIES ENVIRONMENT NVMEN_AUDIO_SILENT=1 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME nvmen.sample.${example}.match
             COMMAND nvmen_nature_tests --match $<TARGET_FILE:nvmen_${example}> $<TARGET_FILE:nvmen> ${example})
    set_tests_properties(nvmen.sample.${example}.match PROPERTIES ENVIRONMENT NVMEN_AUDIO_SILENT=1 RUN_SERIAL TRUE)
endforeach()
