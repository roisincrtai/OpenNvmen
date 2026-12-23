add_subdirectory(core)

add_executable(numen_control_tests control/control_tests.cpp)
target_link_libraries(numen_control_tests PRIVATE numen_control)
add_test(NAME numen.control COMMAND numen_control_tests)

add_executable(numen_asset_budget_tests assets/budget_tests.cpp)
target_compile_options(numen_asset_budget_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.assets.budget COMMAND numen_asset_budget_tests "${PROJECT_SOURCE_DIR}/examples")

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
add_subdirectory(navigation)
add_subdirectory(render)
add_subdirectory(audio)
add_subdirectory(effects)
add_subdirectory(light)

if(APPLE)
    add_executable(numen_example_tests programs/example_tests.cpp)
    target_link_libraries(numen_example_tests PRIVATE "-framework CoreFoundation" "-framework CoreGraphics" "-framework ImageIO")
    target_compile_options(numen_example_tests PRIVATE -Wall -Wextra -Wpedantic)
    foreach(example ocean mountains lake)
        foreach(graphics metal opengl)
            add_test(NAME numen.example.${example}.${graphics}
                     COMMAND numen_example_tests $<TARGET_FILE:numen_${example}> $<TARGET_FILE:numen> ${graphics} ${example})
        endforeach()
        add_test(NAME numen.example.${example}.match
                 COMMAND numen_example_tests --match $<TARGET_FILE:numen_${example}> $<TARGET_FILE:numen> ${example})
    endforeach()
endif()

if(APPLE)
    add_executable(numen_space_tests programs/space_tests.cpp)
    target_link_libraries(numen_space_tests PRIVATE "-framework CoreFoundation" "-framework CoreGraphics" "-framework ImageIO")
    target_compile_options(numen_space_tests PRIVATE -Wall -Wextra -Wpedantic)
    foreach(example alien-star battle-station machine-world star-battle)
        string(REPLACE "-" "_" target ${example})
        foreach(graphics metal opengl)
            add_test(NAME numen.example.${example}.${graphics}
                     COMMAND numen_space_tests $<TARGET_FILE:numen_${target}> $<TARGET_FILE:numen> ${graphics} ${example})
            set_tests_properties(numen.example.${example}.${graphics} PROPERTIES ENVIRONMENT NUMEN_AUDIO_SILENT=1 RUN_SERIAL TRUE)
        endforeach()
        add_test(NAME numen.example.${example}.match
                 COMMAND numen_space_tests --match $<TARGET_FILE:numen_${target}> $<TARGET_FILE:numen> ${example})
        set_tests_properties(numen.example.${example}.match PROPERTIES ENVIRONMENT NUMEN_AUDIO_SILENT=1 RUN_SERIAL TRUE)
    endforeach()
    add_executable(numen_platformer_tests programs/platformer_tests.cpp)
    target_link_libraries(numen_platformer_tests PRIVATE "-framework CoreFoundation" "-framework CoreGraphics" "-framework ImageIO")
    target_compile_options(numen_platformer_tests PRIVATE -Wall -Wextra -Wpedantic)
    foreach(graphics metal opengl)
        add_test(NAME numen.example.platformer.${graphics}
                 COMMAND numen_platformer_tests $<TARGET_FILE:numen_platformer> $<TARGET_FILE:numen> ${graphics})
    endforeach()
    add_test(NAME numen.example.platformer.match COMMAND numen_platformer_tests --match $<TARGET_FILE:numen_platformer> $<TARGET_FILE:numen>)
    set_tests_properties(numen.example.platformer.metal numen.example.platformer.opengl numen.example.platformer.match
                         PROPERTIES ENVIRONMENT "NUMEN_AUDIO_SILENT=1" RESOURCE_LOCK numen_program)
    add_subdirectory(nature)
endif()
