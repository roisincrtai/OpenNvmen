add_executable(numen_asset_tests asset_tests.cpp)
target_link_libraries(numen_asset_tests PRIVATE numen_asset)
target_compile_options(numen_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME numen.asset COMMAND numen_asset_tests "${CMAKE_CURRENT_SOURCE_DIR}/data")
