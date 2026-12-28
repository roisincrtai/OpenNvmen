add_executable(nvmen_navigation_tests navigation_tests.cpp)
target_link_libraries(nvmen_navigation_tests PRIVATE nvmen_navigation)
target_compile_options(nvmen_navigation_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.navigation COMMAND nvmen_navigation_tests)

add_executable(nvmen_navmesh_tests navmesh_tests.cpp)
target_link_libraries(nvmen_navmesh_tests PRIVATE nvmen_navigation)
target_compile_options(nvmen_navmesh_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.navigation.navmesh COMMAND nvmen_navmesh_tests)

add_executable(nvmen_navquery_tests query_tests.cpp)
target_link_libraries(nvmen_navquery_tests PRIVATE nvmen_navigation)
target_compile_options(nvmen_navquery_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.navigation.query COMMAND nvmen_navquery_tests)

add_executable(nvmen_crowd_tests crowd_tests.cpp)
target_link_libraries(nvmen_crowd_tests PRIVATE nvmen_navigation)
target_compile_options(nvmen_crowd_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.navigation.crowd COMMAND nvmen_crowd_tests)

add_executable(nvmen_grid_tests grid_tests.cpp)
target_link_libraries(nvmen_grid_tests PRIVATE nvmen_navigation)
target_compile_options(nvmen_grid_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.navigation.grid COMMAND nvmen_grid_tests)

add_executable(nvmen_behaviour_tests behaviour_tests.cpp)
target_link_libraries(nvmen_behaviour_tests PRIVATE nvmen_navigation)
target_compile_options(nvmen_behaviour_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.navigation.behaviour COMMAND nvmen_behaviour_tests)
