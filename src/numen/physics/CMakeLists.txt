add_library(numen_physics STATIC
    shapes.cpp
    hull.cpp
    mesh.cpp
    tree.cpp
    gjk.cpp
    collide.cpp
    joints.cpp
    world.cpp
    solver.cpp
    character.cpp
    ragdoll.cpp
    vehicle.cpp
    soft.cpp
    world2d.cpp
    debug.cpp
    tiles.cpp
    platformer.cpp)
target_include_directories(numen_physics PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(numen_physics PUBLIC numen_core)
target_compile_features(numen_physics PUBLIC cxx_std_20)
target_compile_options(numen_physics PRIVATE -Wall -Wextra -Wpedantic)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    target_compile_options(numen_physics PRIVATE -O2)
endif()

if(BUILD_TESTING)
    set(NUMEN_PHYSICS_TESTS "${CMAKE_CURRENT_SOURCE_DIR}/../../../tests/physics")
    foreach(suite shapes tree collision queries dynamics joints character determinism stress tiles platformer compound constraints ragdoll vehicle soft world2d parallel)
        add_executable(numen_physics_${suite}_tests "${NUMEN_PHYSICS_TESTS}/${suite}_tests.cpp")
        target_link_libraries(numen_physics_${suite}_tests PRIVATE numen_physics)
        target_compile_options(numen_physics_${suite}_tests PRIVATE -Wall -Wextra -Wpedantic)
        add_test(NAME numen.physics.${suite} COMMAND numen_physics_${suite}_tests)
    endforeach()
endif()
