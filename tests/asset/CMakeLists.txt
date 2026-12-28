add_executable(nvmen_asset_tests asset_tests.cpp)
target_link_libraries(nvmen_asset_tests PRIVATE nvmen_asset)
target_compile_options(nvmen_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME nvmen.asset COMMAND nvmen_asset_tests "${CMAKE_CURRENT_SOURCE_DIR}/data")
