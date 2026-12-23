add_executable(numen_math_tests core/math_tests.cpp)
target_link_libraries(numen_math_tests PRIVATE numen_core)
add_test(NAME numen.core.math COMMAND numen_math_tests)

add_executable(numen_control_tests control/control_tests.cpp)
target_link_libraries(numen_control_tests PRIVATE numen_control)
add_test(NAME numen.control COMMAND numen_control_tests)

if(APPLE)
    add_executable(numen_program_tests programs/program_tests.cpp)
    foreach(graphics metal opengl)
        add_test(NAME numen.example.hello.${graphics}
                 COMMAND numen_program_tests $<TARGET_FILE:numen_hello> $<TARGET_FILE:numen> ${graphics})
    endforeach()
endif()

add_subdirectory(scene)
add_subdirectory(animation)
add_subdirectory(asset)
add_subdirectory(procedural)
add_subdirectory(render)
add_subdirectory(audio)

if(APPLE)
    add_executable(numen_example_tests programs/example_tests.cpp)
    target_link_libraries(numen_example_tests PRIVATE "-framework CoreFoundation" "-framework CoreGraphics" "-framework ImageIO")
    target_compile_options(numen_example_tests PRIVATE -Wall -Wextra -Wpedantic)
    foreach(example ocean)
        foreach(graphics metal opengl)
            add_test(NAME numen.example.${example}.${graphics}
                     COMMAND numen_example_tests $<TARGET_FILE:numen_${example}> $<TARGET_FILE:numen> ${graphics} ${example})
        endforeach()
        add_test(NAME numen.example.${example}.match
                 COMMAND numen_example_tests --match $<TARGET_FILE:numen_${example}> $<TARGET_FILE:numen> ${example})
    endforeach()
endif()
