add_executable(numen_navigation_tests navigation_tests.cpp)
target_link_libraries(numen_navigation_tests PRIVATE numen_navigation)
target_compile_options(numen_navigation_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.navigation COMMAND numen_navigation_tests)

add_executable(numen_navmesh_tests navmesh_tests.cpp)
target_link_libraries(numen_navmesh_tests PRIVATE numen_navigation)
target_compile_options(numen_navmesh_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.navigation.navmesh COMMAND numen_navmesh_tests)

add_executable(numen_navquery_tests query_tests.cpp)
target_link_libraries(numen_navquery_tests PRIVATE numen_navigation)
target_compile_options(numen_navquery_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.navigation.query COMMAND numen_navquery_tests)

add_executable(numen_crowd_tests crowd_tests.cpp)
target_link_libraries(numen_crowd_tests PRIVATE numen_navigation)
target_compile_options(numen_crowd_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.navigation.crowd COMMAND numen_crowd_tests)

add_executable(numen_grid_tests grid_tests.cpp)
target_link_libraries(numen_grid_tests PRIVATE numen_navigation)
target_compile_options(numen_grid_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.navigation.grid COMMAND numen_grid_tests)

add_executable(numen_behaviour_tests behaviour_tests.cpp)
target_link_libraries(numen_behaviour_tests PRIVATE numen_navigation)
target_compile_options(numen_behaviour_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.navigation.behaviour COMMAND numen_behaviour_tests)
