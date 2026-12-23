add_executable(numen_audio_tests audio_tests.cpp)
target_link_libraries(numen_audio_tests PRIVATE numen_audio "-framework AudioToolbox" "-framework CoreFoundation")
target_compile_options(numen_audio_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.audio COMMAND numen_audio_tests)

add_executable(numen_audio_synth_tests synth_tests.cpp)
target_link_libraries(numen_audio_synth_tests PRIVATE numen_audio)
target_compile_options(numen_audio_synth_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.audio.synth COMMAND numen_audio_synth_tests)

add_executable(numen_audio_sounds_tests sounds_tests.cpp)
target_link_libraries(numen_audio_sounds_tests PRIVATE numen_audio)
target_compile_options(numen_audio_sounds_tests PRIVATE -Wall -Wextra -Wpedantic -O2)
add_test(NAME numen.audio.sounds COMMAND numen_audio_sounds_tests)

add_executable(numen_audio_space_tests space_tests.cpp)
target_link_libraries(numen_audio_space_tests PRIVATE numen_audio)
target_compile_options(numen_audio_space_tests PRIVATE -Wall -Wextra -Wpedantic -O2)
add_test(NAME numen.audio.space COMMAND numen_audio_space_tests)

add_executable(numen_audio_budget_tests budget_tests.cpp)
target_link_libraries(numen_audio_budget_tests PRIVATE numen_audio)
target_compile_options(numen_audio_budget_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.audio.budget COMMAND numen_audio_budget_tests)

if(APPLE)
    add_executable(numen_soundscape_tests soundscape_tests.cpp)
    target_compile_options(numen_soundscape_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME numen.example.soundscape COMMAND numen_soundscape_tests $<TARGET_FILE:numen_soundscape> $<TARGET_FILE:numen>)
    set_tests_properties(numen.example.soundscape PROPERTIES RESOURCE_LOCK numen_program)
endif()

get_property(numen_audio_tests DIRECTORY PROPERTY TESTS)
set_tests_properties(${numen_audio_tests} PROPERTIES ENVIRONMENT "NUMEN_AUDIO_SILENT=1")
